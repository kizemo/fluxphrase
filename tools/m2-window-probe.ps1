param(
  [Parameter(Mandatory = $true)][string]$DataDir,
  [int]$ExpectTree = -1,
  [int]$ExpectList = -1,
  [switch]$ExpectEmptyText,
  [switch]$OpenPhraseDialog,
  [string]$DialogClass = 'FluxPhrasePhraseDialog',
  [int]$DialogTimeoutMs = 3000
)

$ErrorActionPreference = 'Stop'

# M2 Task 4 窗口探针：以 --data-dir 启动管理器窗口，按控件 ID 回读
# 分类树/短语列表计数与空态标签可见性，随后用「退出」菜单命令关窗。
# M2 Task 5 增 -OpenPhraseDialog：发 1101 命令后轮询对话框窗口类，
# 找到则发 WM_CLOSE 关掉，并确认管理器窗口仍存活。只读窗口状态；
# 库目录由调用方准备，脚本不删改任何文件。

$script:fail = 0
function Emit-Pass([string]$m) { Write-Output "[PASS] $m" }
function Emit-Fail([string]$m) { Write-Output "[FAIL] $m"; $script:fail++ }
function Emit-Skip([string]$m) { Write-Output "[SKIP] $m" }

if (-not ('FluxProbe.Native' -as [type])) {
  Add-Type -Namespace FluxProbe -Name Native -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr FindWindowW(string lpClassName, string lpWindowName);
[DllImport("user32.dll", SetLastError = true)]
public static extern IntPtr GetDlgItem(IntPtr hDlg, int nIDDlgItem);
[DllImport("user32.dll", EntryPoint = "SendMessageW", SetLastError = true)]
public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr SendMessageText(IntPtr hWnd, uint msg, IntPtr wParam, System.Text.StringBuilder lParam);
[DllImport("user32.dll", SetLastError = true)]
public static extern bool IsWindowVisible(IntPtr hWnd);
[DllImport("user32.dll", SetLastError = true)]
public static extern bool IsWindow(IntPtr hWnd);
[DllImport("user32.dll", SetLastError = true)]
public static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
'@
}

$WM_GETTEXT = 0x000D
$WM_CLOSE = 0x0010
$WM_COMMAND = 0x0111
$TVM_GETCOUNT = 0x1105
$LVM_GETITEMCOUNT = 0x1004
$IDC_SEARCH = 2001
$IDC_TREE = 2002
$IDC_LIST = 2003
$IDC_EMPTY = 2004
$IDC_STATUS = 2005
$CMD_EXIT = 1003
$CMD_PHRASE_NEW = 1101

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'build\Release\FluxPhrase.exe'
if (-not (Test-Path -LiteralPath $exe)) {
  Emit-Fail "exe missing: $exe"
  Write-Output 'PROBE_RESULT=FAIL'
  exit 1
}
"PROBE_EXE=$exe"

$running = @(Get-Process -Name fluxphrase, FluxPhrase -ErrorAction SilentlyContinue)
if ($running.Count -gt 0) {
  Emit-Fail "another instance is running (count=$($running.Count)); single-instance guard would win"
  Write-Output 'PROBE_RESULT=FAIL'
  exit 1
}

$dir = [System.IO.Path]::GetFullPath($DataDir)
if ([System.IO.Directory]::Exists($dir)) {
  Emit-Pass "data dir exists: $dir"
} else {
  [void][System.IO.Directory]::CreateDirectory($dir)
  Emit-Pass "data dir created: $dir"
}
"PROBE_DATADIR=$dir"

$proc = $null
try {
  $proc = Start-Process -FilePath $exe -ArgumentList ('--data-dir "' + $dir + '"') -PassThru
  "PROBE_PID=$($proc.Id)"

  # 必须用 [NullString]::Value 而不是 $null：PowerShell 会把 string 形参的 $null
  # 转成空串，FindWindowW 于是按「标题为空」过滤，恒返回 0（实测踩坑）。
  $anyTitle = [NullString]::Value
  $hwnd = [IntPtr]::Zero
  $deadline = (Get-Date).AddSeconds(10)
  while ((Get-Date) -lt $deadline) {
    $hwnd = [FluxProbe.Native]::FindWindowW('FluxPhraseManagerWindow', $anyTitle)
    if ($hwnd -ne [IntPtr]::Zero) { break }
    if ($proc.HasExited) { break }
    Start-Sleep -Milliseconds 150
  }

  if ($hwnd -eq [IntPtr]::Zero) {
    Emit-Fail "manager window not found within 10s (exited=$($proc.HasExited))"
  } else {
    Emit-Pass 'manager window found'

    $search = [FluxProbe.Native]::GetDlgItem($hwnd, $IDC_SEARCH)
    $tree = [FluxProbe.Native]::GetDlgItem($hwnd, $IDC_TREE)
    $list = [FluxProbe.Native]::GetDlgItem($hwnd, $IDC_LIST)
    $empty = [FluxProbe.Native]::GetDlgItem($hwnd, $IDC_EMPTY)
    $status = [FluxProbe.Native]::GetDlgItem($hwnd, $IDC_STATUS)
    foreach ($pair in @(@('search', $search), @('tree', $tree), @('list', $list), @('empty', $empty), @('status', $status))) {
      if ($pair[1] -eq [IntPtr]::Zero) { Emit-Fail "child control missing: $($pair[0])" } else { Emit-Pass "child control present: $($pair[0])" }
    }

    if ($tree -ne [IntPtr]::Zero) {
      $treeCount = [int][FluxProbe.Native]::SendMessage($tree, $TVM_GETCOUNT, [IntPtr]::Zero, [IntPtr]::Zero)
      "TREE_COUNT=$treeCount"
      if ($ExpectTree -lt 0) {
        Emit-Skip 'tree count not asserted'
      } elseif ($treeCount -eq $ExpectTree) {
        Emit-Pass "tree count $treeCount == $ExpectTree"
      } else {
        Emit-Fail "tree count $treeCount != expected $ExpectTree"
      }
    }

    if ($list -ne [IntPtr]::Zero) {
      $listCount = [int][FluxProbe.Native]::SendMessage($list, $LVM_GETITEMCOUNT, [IntPtr]::Zero, [IntPtr]::Zero)
      "LIST_COUNT=$listCount"
      if ($ExpectList -lt 0) {
        Emit-Skip 'list count not asserted'
      } elseif ($listCount -eq $ExpectList) {
        Emit-Pass "list count $listCount == $ExpectList"
      } else {
        Emit-Fail "list count $listCount != expected $ExpectList"
      }
      $listVisible = [FluxProbe.Native]::IsWindowVisible($list)
      "LIST_VISIBLE=$listVisible"
    }

    if ($empty -ne [IntPtr]::Zero) {
      $sb = New-Object System.Text.StringBuilder 1024
      [void][FluxProbe.Native]::SendMessageText($empty, $WM_GETTEXT, [IntPtr]1024, $sb)
      $emptyText = $sb.ToString()
      $emptyVisible = [FluxProbe.Native]::IsWindowVisible($empty)
      $sha = [System.Security.Cryptography.SHA256]::Create()
      $digest = [System.BitConverter]::ToString($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($emptyText))).Replace('-', '')
      "EMPTY_VISIBLE=$emptyVisible EMPTY_LEN=$($emptyText.Length) EMPTY_SHA=$($digest.Substring(0, 12))"
      if ($ExpectEmptyText) {
        if ($emptyVisible -and $emptyText.Length -ge 10) {
          Emit-Pass 'empty label visible with text'
        } else {
          Emit-Fail "empty label not usable (visible=$emptyVisible len=$($emptyText.Length))"
        }
        if ($list -ne [IntPtr]::Zero -and $listVisible) {
          Emit-Fail 'list still visible while empty label expected'
        } else {
          Emit-Pass 'list hidden while empty label shown'
        }
      } else {
        if ($list -ne [IntPtr]::Zero) {
          if ($listVisible) { Emit-Pass 'list visible for non-empty data' } else { Emit-Fail 'list hidden for non-empty data' }
        }
        if ($emptyVisible) { Emit-Fail 'empty label visible for non-empty data' } else { Emit-Pass 'empty label hidden for non-empty data' }
      }
    }

    if ($OpenPhraseDialog) {
      [void][FluxProbe.Native]::PostMessageW($hwnd, $WM_COMMAND, [IntPtr]$CMD_PHRASE_NEW, [IntPtr]::Zero)
      $dialog = [IntPtr]::Zero
      $dialogDeadline = (Get-Date).AddMilliseconds($DialogTimeoutMs)
      while ((Get-Date) -lt $dialogDeadline) {
        $dialog = [FluxProbe.Native]::FindWindowW($DialogClass, $anyTitle)
        if ($dialog -ne [IntPtr]::Zero) { break }
        if ($proc.HasExited) { break }
        Start-Sleep -Milliseconds 100
      }
      if ($dialog -eq [IntPtr]::Zero) {
        Emit-Fail "dialog '$DialogClass' not found within $($DialogTimeoutMs)ms (exited=$($proc.HasExited))"
      } else {
        Emit-Pass "dialog '$DialogClass' created by command $CMD_PHRASE_NEW"
        [void][FluxProbe.Native]::PostMessageW($dialog, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero)
        $gone = $false
        $closeDeadline = (Get-Date).AddMilliseconds($DialogTimeoutMs)
        while ((Get-Date) -lt $closeDeadline) {
          if (-not [FluxProbe.Native]::IsWindow($dialog)) { $gone = $true; break }
          Start-Sleep -Milliseconds 100
        }
        if ($gone) { Emit-Pass 'dialog closed by WM_CLOSE' } else { Emit-Fail 'dialog still alive after WM_CLOSE' }
        if ([FluxProbe.Native]::IsWindow($hwnd)) {
          Emit-Pass 'manager window alive after dialog closed'
        } else {
          Emit-Fail 'manager window gone after dialog closed'
        }
      }
    }

    [void][FluxProbe.Native]::PostMessageW($hwnd, $WM_COMMAND, [IntPtr]$CMD_EXIT, [IntPtr]::Zero)
    if ($proc.WaitForExit(5000)) {
      Emit-Pass 'exit menu command closed the app'
    } else {
      Emit-Fail 'exit menu command did not stop the app within 5s'
    }
  }
} finally {
  if ($proc -ne $null -and -not $proc.HasExited) {
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  }
}

$left = @(Get-Process -Name fluxphrase, FluxPhrase -ErrorAction SilentlyContinue)
"PROC_LEFT=$($left.Count)"

if ($script:fail -gt 0) {
  Write-Output "PROBE_RESULT=FAIL FAILURES=$($script:fail)"
  exit 1
}
Write-Output 'PROBE_RESULT=PASS'
exit 0
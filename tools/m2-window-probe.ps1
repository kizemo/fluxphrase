param(
  [Parameter(Mandatory = $true)][string]$DataDir,
  [int]$ExpectTree = -1,
  [int]$ExpectList = -1,
  [switch]$ExpectEmptyText,
  [switch]$OpenPhraseDialog,
  [string]$DialogClass = 'FluxPhrasePhraseDialog',
  [int]$DialogTimeoutMs = 3000,
  [int]$SelectRow = -1,
  [int]$InvokeCmd = 0,
  [string]$SearchText = '',
  [int]$ExpectCategory = -1,
  [string]$ExpectIdOrder = '',
  [string]$ExpectSortOrder = '',
  [string]$ExpectStatusHex = ''
)

$ErrorActionPreference = 'Stop'

# M2 Task 4 窗口探针：以 --data-dir 启动管理器窗口，按控件 ID 回读
# 分类树/短语列表计数与空态标签可见性，随后用「退出」菜单命令关窗。
# M2 Task 5 增 -OpenPhraseDialog：发 1101 命令后轮询对话框窗口类，
# 找到则发 WM_CLOSE 关掉，并确认管理器窗口仍存活。只读窗口状态；
# 库目录由调用方准备，脚本不删改任何文件。
# M2 Task 6 排序取证：-SelectRow 用跨进程 LVM_SETITEMSTATE 选中列表行
# （LVITEMW 必须写进目标进程地址空间，故 VirtualAllocEx + WriteProcessMemory，
# x64 偏移 0 mask / 4 iItem / 12 state / 16 stateMask）；-InvokeCmd 向管理器
# 窗口 PostMessage 一条 WM_COMMAND，wParam 高 16 位必须为 0，否则被 WM_COMMAND
# 里 code != 0 的分支吞掉；-SearchText 用 WM_SETTEXT 触发 EN_CHANGE；断言状态栏
# 与库文件顺序（-ExpectIdOrder 按显示序 sort,id；-ExpectSortOrder 按 id 升序读 sort）。
# 状态栏期望子串以 UTF-8 hex 传参（-ExpectStatusHex），脚本输出仍全为 ASCII 标记。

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
[DllImport("kernel32.dll", SetLastError = true)]
public static extern IntPtr OpenProcess(int dwFlags, bool bInheritHandle, int dwProcessId);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern IntPtr VirtualAllocEx(IntPtr hProcess, IntPtr lpAddress, UIntPtr dwSize, int flAllocationType, int flProtect);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool VirtualFreeEx(IntPtr hProcess, IntPtr lpAddress, UIntPtr dwSize, int dwFreeType);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool WriteProcessMemory(IntPtr hProcess, IntPtr lpBaseAddress, byte[] lpBuffer, UIntPtr nSize, out IntPtr lpNumberOfBytesWritten);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool CloseHandle(IntPtr hObject);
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
$WM_SETTEXT = 0x000C
$LVM_GETNEXTITEM = 0x1000 + 12
$LVM_SETITEMSTATE = 0x1000 + 43
$LVIF_STATE = 0x0008
$LVIS_FOCUSED = 0x0001
$LVIS_SELECTED = 0x0002
$PROCESS_VM_OPERATION = 0x0008
$PROCESS_VM_WRITE = 0x0010
$PROCESS_VM_READ = 0x0020
$PROCESS_QUERY_INFORMATION = 0x0400
$MEM_COMMIT = 0x00001000
$MEM_RELEASE = 0x00008000
$PAGE_READWRITE = 0x04

function Get-Sha12 {
  param([string]$Text)
  $sha = [System.Security.Cryptography.SHA256]::Create()
  $digest = [System.BitConverter]::ToString($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($Text))).Replace('-', '')
  return $digest.Substring(0, 12)
}

function ConvertFrom-HexUtf8 {
  param([string]$Hex)
  $bytes = New-Object byte[] ($Hex.Length / 2)
  for ($i = 0; $i -lt $bytes.Length; $i++) { $bytes[$i] = [Convert]::ToByte($Hex.Substring($i * 2, 2), 16) }
  return [System.Text.Encoding]::UTF8.GetString($bytes)
}

function Get-StatusText {
  param([IntPtr]$Hwnd)
  $sb = New-Object System.Text.StringBuilder 1024
  [void][FluxProbe.Native]::SendMessageText($Hwnd, $WM_GETTEXT, [IntPtr]1024, $sb)
  return $sb.ToString()
}

# LVM_SETITEMSTATE 的 lParam 是指向 LVITEMW 的指针，必须落在目标进程地址空间内；
# 回读用 LVM_GETNEXTITEM（参数是值不是指针，跨进程安全）确认选中行号。
function Set-RemoteListSelection {
  param([IntPtr]$List, [int]$Row, [int]$ProcessId)
  $attr = $PROCESS_VM_OPERATION -bor $PROCESS_VM_WRITE -bor $PROCESS_VM_READ -bor $PROCESS_QUERY_INFORMATION
  $handle = [FluxProbe.Native]::OpenProcess($attr, $false, $ProcessId)
  if ($handle -eq [IntPtr]::Zero) { return 'SEL=OPEN_FAIL' }
  try {
    $size = 64
    $remote = [FluxProbe.Native]::VirtualAllocEx($handle, [IntPtr]::Zero, [UIntPtr]$size, $MEM_COMMIT, $PAGE_READWRITE)
    if ($remote -eq [IntPtr]::Zero) { return 'SEL=ALLOC_FAIL' }
    $buf = New-Object byte[] $size
    [void][System.BitConverter]::GetBytes([uint32]$LVIF_STATE).CopyTo($buf, 0)
    [void][System.BitConverter]::GetBytes([int32]$Row).CopyTo($buf, 4)
    [void][System.BitConverter]::GetBytes([uint32]($LVIS_FOCUSED -bor $LVIS_SELECTED)).CopyTo($buf, 12)
    [void][System.BitConverter]::GetBytes([uint32]($LVIS_FOCUSED -bor $LVIS_SELECTED)).CopyTo($buf, 16)
    $written = [IntPtr]::Zero
    if (-not [FluxProbe.Native]::WriteProcessMemory($handle, $remote, $buf, [UIntPtr]$size, [ref]$written)) { return 'SEL=WRITE_FAIL' }
    [void][FluxProbe.Native]::SendMessage($List, $LVM_SETITEMSTATE, [IntPtr]$Row, $remote)
    $sel = [int][FluxProbe.Native]::SendMessage($List, $LVM_GETNEXTITEM, [IntPtr](-1), [IntPtr]$LVIS_SELECTED)
    [void][FluxProbe.Native]::VirtualFreeEx($handle, $remote, [UIntPtr]::Zero, $MEM_RELEASE)
    return "SEL=$sel"
  } finally {
    [void][FluxProbe.Native]::CloseHandle($handle)
  }
}

function Get-PhraseRecords {
  param([string]$Path)
  $items = @()
  $cur = $null
  $inPhrases = $false
  foreach ($line in [System.IO.File]::ReadAllLines($Path)) {
    if ($line -match '^phrases:') { $inPhrases = $true; continue }
    if (-not $inPhrases) { continue }
    if ($line -match '^\S') { break }
    if ($line -match '^\s*-?\s*id:\s*(\d+)\s*$') {
      if ($cur -ne $null) { $items += $cur }
      $cur = [pscustomobject]@{ id = [int]$Matches[1]; category_id = -1; sort = -1 }
      continue
    }
    if ($cur -ne $null -and $line -match '^\s*category_id:\s*(\d+)\s*$') { $cur.category_id = [int]$Matches[1]; continue }
    if ($cur -ne $null -and $line -match '^\s*sort:\s*(\d+)\s*$') { $cur.sort = [int]$Matches[1]; continue }
  }
  if ($cur -ne $null) { $items += $cur }
  return $items
}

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

    $interacted = $false
    $canInvoke = $true
    if ($SearchText -ne '') {
      if ($search -eq [IntPtr]::Zero) {
        Emit-Fail 'search control missing for -SearchText'
        $canInvoke = $false
      } else {
        $sbSearch = New-Object System.Text.StringBuilder
        [void]$sbSearch.Append($SearchText)
        [void][FluxProbe.Native]::SendMessageText($search, $WM_SETTEXT, [IntPtr]::Zero, $sbSearch)
        "SEARCH_LEN=$($SearchText.Length) SEARCH_SHA=$(Get-Sha12 $SearchText)"
        Start-Sleep -Milliseconds 600
        $interacted = $true
      }
    }
    if ($SelectRow -ge 0) {
      if ($list -eq [IntPtr]::Zero) {
        Emit-Fail 'list control missing for -SelectRow'
        $canInvoke = $false
      } else {
        $selMark = Set-RemoteListSelection -List $list -Row $SelectRow -ProcessId $proc.Id
        "SELECT_ROW_REQ=$SelectRow $selMark"
        if ($selMark -eq "SEL=$SelectRow") {
          Emit-Pass "list row $SelectRow selected cross-process"
          $interacted = $true
        } else {
          Emit-Skip "list row selection unconfirmed ($selMark); reorder command not invoked"
          $canInvoke = $false
        }
      }
    }
    if ($InvokeCmd -ne 0) {
      if (-not $canInvoke) {
        Emit-Skip "command $InvokeCmd not invoked (prerequisite unconfirmed)"
      } else {
        [void][FluxProbe.Native]::PostMessageW($hwnd, $WM_COMMAND, [IntPtr]$InvokeCmd, [IntPtr]::Zero)
        "INVOKE_CMD=$InvokeCmd"
        Start-Sleep -Milliseconds 800
        $interacted = $true
      }
    }
    if ($ExpectStatusHex -ne '') {
      if ($status -eq [IntPtr]::Zero) {
        Emit-Fail 'status control missing for -ExpectStatusHex'
      } else {
        $statusText = Get-StatusText $status
        $expected = ConvertFrom-HexUtf8 $ExpectStatusHex
        "STATUS_LEN=$($statusText.Length) STATUS_SHA=$(Get-Sha12 $statusText) EXPECT_SHA=$(Get-Sha12 $expected) EXPECT_LEN=$($expected.Length)"
        if ($statusText.Contains($expected)) {
          Emit-Pass 'status bar contains expected text'
        } else {
          Emit-Fail 'status bar missing expected text'
        }
      }
    }
    if (-not $interacted) { Emit-Skip 'no reorder interaction requested' }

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

if ($ExpectIdOrder -ne '' -or $ExpectSortOrder -ne '') {
  $yaml = Join-Path $dir 'phrases.yaml'
  if (-not (Test-Path -LiteralPath $yaml)) {
    Emit-Fail "library file missing: $yaml"
  } elseif ($ExpectCategory -lt 0) {
    Emit-Skip 'id/sort order assertion skipped without -ExpectCategory'
  } else {
    $records = @(Get-PhraseRecords $yaml | Where-Object { $_.category_id -eq $ExpectCategory })
    $display = @($records | Sort-Object @{Expression = 'sort'; Descending = $false }, @{Expression = 'id'; Descending = $false })
    $byId = @($records | Sort-Object @{Expression = 'id'; Descending = $false })
    "YAML_CATEGORY=$ExpectCategory YAML_ROWS=$($records.Count)"
    "YAML_IDORDER=$(($display | ForEach-Object { $_.id }) -join ',')"
    "YAML_SORTORDER=$(($byId | ForEach-Object { $_.sort }) -join ',')"
    if ($ExpectIdOrder -ne '') {
      $actualId = ($display | ForEach-Object { $_.id }) -join ','
      if ($actualId -eq $ExpectIdOrder) { Emit-Pass "phrase id order equals $ExpectIdOrder" } else { Emit-Fail "phrase id order $actualId != expected $ExpectIdOrder" }
    }
    if ($ExpectSortOrder -ne '') {
      $actualSort = ($byId | ForEach-Object { $_.sort }) -join ','
      if ($actualSort -eq $ExpectSortOrder) { Emit-Pass "phrase sort values equal $ExpectSortOrder" } else { Emit-Fail "phrase sort values $actualSort != expected $ExpectSortOrder" }
    }
  }
}

if ($script:fail -gt 0) {
  Write-Output "PROBE_RESULT=FAIL FAILURES=$($script:fail)"
  exit 1
}
Write-Output 'PROBE_RESULT=PASS'
exit 0
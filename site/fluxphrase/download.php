<?php
/** FluxPhrase installer redirect with download counting. */
declare(strict_types=1);
require_once __DIR__ . DIRECTORY_SEPARATOR . 'count-lib.php';
const INSTALLER_PATTERN = '/^FluxPhrase-(\d+\.\d+(?:\.\d+)?)-setup\.exe$/i';
function respond_plain(int $status, string $message): void {
    http_response_code($status);
    header('Content-Type: text/plain; charset=utf-8');
    header('Cache-Control: no-store');
    echo $message, "\n";
    exit;
}
$byVersion = [];
foreach (scandir(__DIR__) ?: [] as $entry) {
    if (!is_file(__DIR__ . DIRECTORY_SEPARATOR . $entry)) continue;
    if (preg_match(INSTALLER_PATTERN, $entry, $m) === 1) $byVersion[$m[1]] = $entry;
}
$requested = isset($_GET['file']) ? (string) $_GET['file'] : '';
if (($qpos = strpos($requested, '?')) !== false) $requested = substr($requested, 0, $qpos);
$targetFile = null;
$targetVersion = null;
if ($requested !== '') {
    if (preg_match(INSTALLER_PATTERN, $requested, $m) !== 1) respond_plain(400, 'Invalid installer file name.');
    $candidate = realpath(__DIR__ . DIRECTORY_SEPARATOR . $requested);
    if ($candidate === false || dirname($candidate) !== realpath(__DIR__)) respond_plain(404, 'Installer not found.');
    $targetFile = $requested;
    $targetVersion = $m[1];
} else {
    if ($byVersion === []) respond_plain(404, 'No FluxPhrase installer was found.');
    uksort($byVersion, 'version_compare');
    $targetVersion = array_key_last($byVersion);
    $targetFile = $byVersion[$targetVersion];
}
$resolved = realpath(__DIR__ . DIRECTORY_SEPARATOR . $targetFile);
if ($resolved === false || dirname($resolved) !== realpath(__DIR__)) respond_plain(500, 'Installer path validation failed.');
if (($_SERVER['REQUEST_METHOD'] ?? 'GET') === 'GET') header('X-Download-Count: ' . fluxphrase_bump_download_count());
header('Cache-Control: no-store, no-cache, must-revalidate');
header('Pragma: no-cache');
header('X-Content-Type-Options: nosniff');
header('X-Latest-Version: ' . $targetVersion);
// Append the file mtime as a cache tag: the CDN keeps static files for up to two
// hours, so a plain redirect can hand out a stale installer after a re-upload.
header('Location: ./' . rawurlencode($targetFile) . '?v=' . (string)filemtime($resolved), true, 302);
exit;

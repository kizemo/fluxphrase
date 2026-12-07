<?php
/** Server-local counter. The upload allowlist never overwrites its JSON state. */
declare(strict_types=1);
// One observed GitHub v1.0.0 asset download at the 2026-12-07 release check.
const FLUXPHRASE_DOWNLOAD_BASELINE = 1;
const FLUXPHRASE_DOWNLOAD_COUNT_FILE = 'download-count.json';
function fluxphrase_read_download_count(): int {
    $file = __DIR__ . DIRECTORY_SEPARATOR . FLUXPHRASE_DOWNLOAD_COUNT_FILE;
    if (!is_file($file)) return FLUXPHRASE_DOWNLOAD_BASELINE;
    $raw = @file_get_contents($file);
    if ($raw === false) return FLUXPHRASE_DOWNLOAD_BASELINE;
    $data = json_decode($raw, true);
    if (!is_array($data) || !isset($data['count']) || !is_numeric($data['count'])) return FLUXPHRASE_DOWNLOAD_BASELINE;
    return (int) $data['count'];
}
function fluxphrase_bump_download_count(): int {
    $file = __DIR__ . DIRECTORY_SEPARATOR . FLUXPHRASE_DOWNLOAD_COUNT_FILE;
    $handle = @fopen($file, 'c+');
    if ($handle === false) return fluxphrase_read_download_count();
    $next = FLUXPHRASE_DOWNLOAD_BASELINE + 1;
    if (flock($handle, LOCK_EX)) {
        $raw = stream_get_contents($handle);
        $data = json_decode((string) $raw, true);
        $current = (is_array($data) && isset($data['count']) && is_numeric($data['count'])) ? (int) $data['count'] : FLUXPHRASE_DOWNLOAD_BASELINE;
        $next = $current + 1;
        ftruncate($handle, 0);
        rewind($handle);
        fwrite($handle, json_encode(['count' => $next, 'updated_at' => gmdate('c')], JSON_UNESCAPED_UNICODE | JSON_PRETTY_PRINT) . "\n");
        fflush($handle);
        flock($handle, LOCK_UN);
    }
    fclose($handle);
    return $next;
}

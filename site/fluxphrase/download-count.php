<?php
/** FluxPhrase download-count endpoint. */
declare(strict_types=1);
require_once __DIR__ . DIRECTORY_SEPARATOR . 'count-lib.php';
header('Content-Type: application/json; charset=utf-8');
header('Cache-Control: no-store, no-cache, must-revalidate');
header('Pragma: no-cache');
header('X-Content-Type-Options: nosniff');
echo json_encode([
    'count' => fluxphrase_read_download_count(),
    'baseline' => FLUXPHRASE_DOWNLOAD_BASELINE,
    'updated_at' => gmdate('c'),
], JSON_UNESCAPED_UNICODE) . "\n";

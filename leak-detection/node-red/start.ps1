$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

$secretsPath = Join-Path $PSScriptRoot 'data\telegram.env'
if (Test-Path -LiteralPath $secretsPath) {
    foreach ($line in Get-Content -LiteralPath $secretsPath) {
        $parts = $line.Split('=', 2)
        if ($parts.Count -ne 2 -or $parts[0].StartsWith('#')) { continue }
        if ($parts[0] -in @('TELEGRAM_BOT_TOKEN', 'TELEGRAM_CHAT_ID')) {
            [Environment]::SetEnvironmentVariable($parts[0], $parts[1], 'Process')
        }
    }
}

& '.\runtime\node_modules\.bin\node-red.cmd' --userDir '.\data' --port 1880

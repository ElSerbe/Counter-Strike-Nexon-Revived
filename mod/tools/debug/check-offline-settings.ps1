param(
    [Parameter(Mandatory = $true)]
    [string]$LauncherSettings
)

try {
    $settings = Get-Content -LiteralPath $LauncherSettings -Raw -ErrorAction Stop |
        ConvertFrom-Json -ErrorAction Stop
}
catch {
    Write-Output 'Offline settings could not be verified.'
    exit 2
}

if ($settings.OnlinePlay -isnot [bool] -or $settings.LanPlay -isnot [bool]) {
    Write-Output 'Online Play and LAN Play must both be explicitly configured.'
    exit 2
}

if ($settings.OnlinePlay -or $settings.LanPlay) {
    Write-Output 'Online Play or LAN Play is enabled.'
    exit 1
}

Write-Output 'Online Play and LAN Play are both disabled.'
exit 0

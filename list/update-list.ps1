# Makes Website\maps.json, the map list that DLeveryMaps reads from https://dleverymaps.aidellm.com/maps.json.
# Uses only modifyapp.com's public API, at under 60 requests a minute, and waits when the site asks to.
# The details of a map are asked for once, then again only when the site says the map changed.
param(
    [string]$Out = (Join-Path $PSScriptRoot '..\Website\maps.json'),
    [string]$Cache = (Join-Path $PSScriptRoot 'details-cache.json'),
    [int]$DailyLimit = 50   # maps each player may download per day; the mod follows this number (1 to 100)
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$Api = 'https://modifyapp.com/api/v2'
$utf8 = New-Object Text.UTF8Encoding($false)
$script:last = [DateTime]::MinValue
$script:requests = 0

function Get-Api([string]$path) {
    for ($try = 1; ; $try++) {
        $wait = 1100 - ([DateTime]::UtcNow - $script:last).TotalMilliseconds
        if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]$wait) }
        $script:last = [DateTime]::UtcNow
        $script:requests++
        try {
            $r = Invoke-WebRequest -UseBasicParsing -UserAgent 'DLeveryMaps-list/1.8' -TimeoutSec 60 -Uri "$Api/$path"
            return $r.Content | ConvertFrom-Json
        } catch {
            $resp = $_.Exception.Response
            $code = if ($resp) { [int]$resp.StatusCode } else { 0 }
            if ($code -eq 404 -or $try -ge 4) { throw }
            $secs = 5 * $try
            if ($code -eq 429 -or $code -eq 503) {
                $after = 0
                [void][int]::TryParse([string]$resp.Headers['Retry-After'], [ref]$after)
                $secs = if ($after -gt 0) { $after } else { 60 }
                if ($secs -gt 900) { throw "modifyapp.com asks to wait $([math]::Ceiling($secs / 60)) minutes. Run this again later: it continues where it stopped." }
            }
            Write-Host "  waiting $secs seconds ($($_.Exception.Message))"
            Start-Sleep -Seconds $secs
        }
    }
}

# Some PowerShell versions turn dates into DateTime objects.
function Iso($d) { if ($d -is [DateTime]) { $d.ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ') } else { [string]$d } }

# ---- what we already know
$known = @{}
if (Test-Path $Cache) {
    foreach ($d in ([IO.File]::ReadAllText($Cache) | ConvertFrom-Json).maps) { $known[[int]$d.id] = $d }
}
function Save-Cache {
    $json = @{ maps = @($known.Values) } | ConvertTo-Json -Depth 4 -Compress
    [IO.File]::WriteAllText("$Cache.tmp", $json, $utf8)
    Move-Item -Force "$Cache.tmp" $Cache
}

# ---- the list: 60 maps per request
$mods = New-Object Collections.ArrayList
$seen = @{}
$page = 1
do {
    $r = Get-Api "games/rocket-league/mods?type=map&sort=newest&pageSize=60&page=$page"
    foreach ($m in $r.items) {
        if ($m.contentType -eq 'map' -and -not $seen[[int]$m.id]) { $seen[[int]$m.id] = $true; [void]$mods.Add($m) }
    }
    Write-Host "Map list: $($mods.Count) of $($r.total)"
    $page++
} while (($page - 1) * 60 -lt $r.total)
if ($mods.Count -lt $r.total * 0.95) { throw "Only $($mods.Count) of $($r.total) maps were received. maps.json was not changed." }

# ---- the file of each new or changed map
$todo = @($mods | Where-Object { $k = $known[[int]$_.id]; -not $k -or (Iso $k.updated) -ne (Iso $_.updatedAt) })
Write-Host "$($todo.Count) new or changed maps to read (about $([math]::Ceiling($todo.Count * 1.2 / 60)) min)"
$n = 0
$failed = 0
try {
    foreach ($m in $todo) {
        $n++
        try { $d = Get-Api "mods/$($m.publicId)" }
        catch {
            if ($_.Exception.Message -like 'modifyapp.com asks*') { throw }
            Write-Host "  $($m.name): $($_.Exception.Message)"
            $failed++
            continue
        }
        # The newest release that has an archive.
        $best = $null
        $bestDate = ''
        foreach ($rel in $d.releases) {
            $date = Iso $rel.submittedAt
            $f = @($rel.files | Where-Object { $_.fileName -match '\.(zip|rar|7z)$' -and $_.downloadUrl -match '^/api/v2/files/[A-Za-z0-9]+/download$' })[0]
            if ($f -and (-not $best -or $date -gt $bestDate)) { $best = @{ rel = $rel; file = $f }; $bestDate = $date }
        }
        $known[[int]$m.id] = [pscustomobject]@{
            id       = [int]$m.id
            updated  = Iso $m.updatedAt
            version  = if ($best) { [string]$best.rel.version } else { '' }
            file     = if ($best) { ($best.file.downloadUrl -split '/')[4] } else { '' }
            released = $bestDate
            size     = if ($best) { [long]$best.file.sizeBytes } else { 0 }
        }
        if ($n % 20 -eq 0) { Write-Host "  $n / $($todo.Count)"; Save-Cache }
    }
} finally { Save-Cache }
if ($failed -gt 20) { throw "$failed maps could not be read. maps.json was not changed; run this again later." }

# ---- maps.json
$maps = foreach ($m in $mods) {
    $k = $known[[int]$m.id]
    if (-not $k) { continue } # could not be read: next time
    $author = if ($m.creditName) { $m.creditName } elseif ($m.owner) { $m.owner.name } else { '' }
    [ordered]@{
        id = [int]$m.id; key = [string]$m.publicId; title = [string]$m.name; author = [string]$author; image = [string]$m.bannerUrl
        downloads = [int]$m.downloadCount; rating = [double]$m.ratingAverage; votes = [int]$m.ratingCount
        version = $k.version; file = $k.file; released = Iso $k.released; size = [long]$k.size
    }
}
$maps = @($maps)
$doc = [ordered]@{
    format = 1
    generated = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
    source = 'https://modifyapp.com/rocket-league/maps'
    dailyLimit = $DailyLimit
    maps = $maps
}
$Out = [IO.Path]::GetFullPath($Out)
[IO.File]::WriteAllText("$Out.tmp", ($doc | ConvertTo-Json -Depth 4 -Compress), $utf8)
Move-Item -Force "$Out.tmp" $Out
Write-Host ''
Write-Host "Done: $($maps.Count) maps, $([math]::Round((Get-Item $Out).Length / 1KB)) KB, $script:requests requests."
Write-Host "Now upload this file to the root of DLeveryMaps.aidellm.com:"
Write-Host "  $Out"

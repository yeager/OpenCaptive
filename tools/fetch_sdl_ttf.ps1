$ErrorActionPreference = 'Stop'

# Fetch a released SDL_ttf version and retry interrupted submodule downloads.
git clone --depth 1 --branch release-3.2.2 https://github.com/libsdl-org/SDL_ttf.git SDL3_ttf-src
if ($LASTEXITCODE -ne 0) { throw 'SDL_ttf clone failed' }

$downloaded = $false
for ($attempt = 1; $attempt -le 3; $attempt++) {
    git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 -C SDL3_ttf-src submodule update --init --recursive
    if ($LASTEXITCODE -eq 0) {
        $downloaded = $true
        break
    }
    if ($attempt -lt 3) { Start-Sleep -Seconds (5 * $attempt) }
}
if (-not $downloaded) { throw 'SDL_ttf submodule download failed after three attempts' }

# Upload this repository to GitHub with a fine-grained personal access token.
#
#   .\tools\github_upload.ps1 -Repo SoarCYD
#   .\tools\github_upload.ps1 -Repo SoarCYD -Private
#
# The token is read from $env:GITHUB_TOKEN, or from secrets\github-token.txt,
# or from secrets\github-token.dpapi (Windows DPAPI-encrypted, see
# secrets\README.md). The script:
#   1. refuses to run if the token file is not ignored;
#   2. checks the token and resolves your login;
#   3. creates the repository if it does not exist;
#   4. commits everything that is not ignored and pushes to main.
#
# It never writes the token into .git/config: the push URL is only used for
# that one command and the token is masked in every message.
param(
    [string]$Repo = 'SoarCYD',
    [string]$TokenFile = 'secrets\github-token.txt',
    [string]$DpapiFile = 'secrets\github-token.dpapi',
    [string]$Description = 'SoarCYD - PicaSim R/C flight simulator on the Cheap Yellow Display (ESP32)',
    [switch]$Private
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

function Read-Token {
    if ($env:GITHUB_TOKEN) { return $env:GITHUB_TOKEN }
    if (Test-Path $DpapiFile) {
        $secure = Get-Content $DpapiFile -Raw | ConvertTo-SecureString
        $bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
        try { return [Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr) }
        finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr) }
    }
    if (Test-Path $TokenFile) {
        $raw = Get-Content $TokenFile -Raw
        $m = [regex]::Match($raw, '(gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,})')
        if ($m.Success) { return $m.Value }
    }
    throw "No GitHub token. Set `$env:GITHUB_TOKEN, or see secrets\README.md."
}

$token = Read-Token
$masked = $token.Substring(0, [Math]::Min(4, $token.Length)) + '...' +
          $token.Substring([Math]::Max(0, $token.Length - 4))

if (-not (Test-Path .git)) {
    git init | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'git init failed' }
}
foreach ($f in @($TokenFile, $DpapiFile)) {
    if (Test-Path $f) {
        git check-ignore -q $f
        if ($LASTEXITCODE -ne 0) {
            throw "'$f' is NOT ignored by git - refusing to continue. Fix .gitignore first."
        }
    }
}

$headers = @{
    Authorization = "Bearer $token"
    Accept        = 'application/vnd.github+json'
    'User-Agent'  = 'soarcyd'
}

Write-Host "Checking the token ($masked)..."
$user = Invoke-RestMethod -Uri 'https://api.github.com/user' -Headers $headers
$owner = $user.login
Write-Host "GitHub user: $owner"

$repoUrl = "https://api.github.com/repos/$owner/$Repo"
$exists = $true
try {
    Invoke-RestMethod -Uri $repoUrl -Headers $headers | Out-Null
} catch {
    $exists = $false
}
if (-not $exists) {
    Write-Host "Creating $owner/$Repo ..."
    $body = @{
        name        = $Repo
        private     = [bool]$Private
        description = $Description
    } | ConvertTo-Json
    Invoke-RestMethod -Method Post -Uri 'https://api.github.com/user/repos' -Headers $headers `
        -Body $body -ContentType 'application/json' | Out-Null
}

Write-Host 'Staging files...'
git add -A
if ($LASTEXITCODE -ne 0) { throw 'git add failed' }

git -c user.name="$owner" -c user.email="$owner@users.noreply.github.com" commit -m 'SoarCYD'
if ($LASTEXITCODE -ne 0) { Write-Host 'Nothing new to commit.' }

git branch -M main
Write-Host "Pushing to $owner/$Repo ..."
git push "https://x-access-token:$token@github.com/$owner/$Repo.git" main
if ($LASTEXITCODE -ne 0) { throw 'git push failed' }
# Tags make the release pages (the script itself never prints the URL with the token).
git push "https://x-access-token:$token@github.com/$owner/$Repo.git" --tags
if ($LASTEXITCODE -ne 0) { throw 'git push --tags failed' }

$remotes = @(git remote)
if ($remotes -contains 'origin') {
    git remote set-url origin "https://github.com/$owner/$Repo.git"
} else {
    git remote add origin "https://github.com/$owner/$Repo.git"
}
git fetch origin
git branch --set-upstream-to=origin/main main | Out-Null

Write-Host ''
Write-Host "Done: https://github.com/$owner/$Repo"
Write-Host 'Enable GitHub Pages once: Settings -> Pages -> Source: GitHub Actions.'
Write-Host 'Revoke the token when you no longer need it: https://github.com/settings/tokens'

[CmdletBinding()]
param(
    [ValidateSet("dev", "release", "min")]
    [string]$Profile = "release",
    [string]$OutPath = "",
    [switch]$GuiSubsystem,
    [switch]$LocalCodex,
    [switch]$D3D12,
    [switch]$SkipCheck
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "env.ps1")

if ([string]::IsNullOrWhiteSpace($OutPath)) {
    $targetDir = Join-Path $repoRoot "target"
    New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
    $fileName = if ($LocalCodex) { "HemoQuota-Local.exe" } else { "HemoQuota.exe" }
    $OutPath = Join-Path $targetDir $fileName
} else {
    $parent = Split-Path -Parent $OutPath
    if (-not [string]::IsNullOrWhiteSpace($parent)) {
        New-Item -ItemType Directory -Force -Path $parent | Out-Null
    }
}

$OutPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutPath)
Push-Location $repoRoot
try {
    if (-not $SkipCheck) {
        Write-Host "[HemoQuota] blood check ..."
        & blood check
        if ($LASTEXITCODE -ne 0) { throw "blood check failed with exit $LASTEXITCODE" }
    }

    $entry = if ($LocalCodex) { "hemoquota.offline.main" } else { "hemoquota.main" }
    $args = @("build", $entry, "-o", $OutPath)
    switch ($Profile) {
        "dev"     { $args += "--dev" }
        "release" { $args += "--release" }
        "min"     { $args += @("--opt", "z", "--lto", "thin", "--strip-blame") }
    }

    Write-Host "[HemoQuota] blood $($args -join ' ')"
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    . (Join-Path $PSScriptRoot "prepare-ui.ps1")
    $target = (New-Item -ItemType Directory -Force -Path "$repoRoot/target").FullName
    $name = "build-" + [Guid]::NewGuid().ToString("N")
    $stage = (New-Item -ItemType Directory -Path (Join-Path $target $name)).FullName
    try {
        New-HemoQuotaBuildTree -Root $repoRoot -Stage $stage -D3D12:$D3D12
        if ($LocalCodex) {
            # Keep the network shim and its import library out of the offline binary.
            $manifest = Join-Path $stage "app/package.blood"
            $package = (Get-Content -LiteralPath $manifest -Raw -Encoding utf8).
                Replace('entry: "hemoquota.main"', 'entry: "hemoquota.offline.main"').
                Replace('"ffi/winhttp_shim.c", ', '').
                Replace('"winhttp", ', '')
            Set-Content -LiteralPath $manifest -Value $package -NoNewline -Encoding utf8
        }
        Push-Location $stage
        try {
            & blood @args --db (Join-Path $stage "store")
            $exitCode = $LASTEXITCODE
        } finally {
            Pop-Location
        }
    } finally {
        $resolved = (Resolve-Path -LiteralPath $stage).Path
        if ((Split-Path -Parent $resolved) -eq $target -and (Split-Path -Leaf $resolved) -eq $name) {
            Remove-Item -LiteralPath $resolved -Recurse -Force
        }
    }
    $sw.Stop()
    if ($exitCode -ne 0) { throw "blood build failed with exit $exitCode" }

    if ($GuiSubsystem) {
        # Patch PE OptionalHeader.Subsystem from CUI (3) to WINDOWS_GUI (2) in-place
        # without requiring a separate manifest, keeping `blood test` console-capable
        # while suppressing any console flash on double-click launch.
        $bytes = [System.IO.File]::ReadAllBytes($OutPath)
        $peOffset = [System.BitConverter]::ToInt32($bytes, 0x3C)
        $magic = [System.BitConverter]::ToUInt16($bytes, $peOffset + 24)
        if ($magic -ne 0x20B) {
            throw "Unexpected PE optional header magic: 0x$($magic.ToString('X'))"
        }
        # PE32+ OptionalHeader starts at peOffset + 24; Subsystem is at offset 68 (u16).
        $subsysOff = $peOffset + 24 + 68
        $oldSubsys = [System.BitConverter]::ToUInt16($bytes, $subsysOff)
        if ($oldSubsys -eq 3) {
            $bytes[$subsysOff] = 2
            $bytes[$subsysOff + 1] = 0
            [System.IO.File]::WriteAllBytes($OutPath, $bytes)
            Write-Host "[HemoQuota] Patched PE subsystem: CUI(3) -> WINDOWS_GUI(2)"
        }
    }

    & (Join-Path $PSScriptRoot "embed-icon.ps1") -Path $OutPath
    $info = Get-Item $OutPath
    Write-Host ("[HemoQuota] Built {0} in {1} ms ({2:N0} bytes / {3:N1} KB / {4:N2} MB)" -f `
        $info.FullName, $sw.ElapsedMilliseconds, $info.Length, ($info.Length / 1KB), ($info.Length / 1MB))
} finally {
    Pop-Location
}

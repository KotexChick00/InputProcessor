#requires -Version 7
<#
.SYNOPSIS
Runs clang-tidy on the files about to be committed and reports only the lines that changed.

.DESCRIPTION
Checks the staged files (git add), or with -Base everything changed since the branch left that ref. A changed header
is checked through a .cpp that includes it. The checks are in the .clang-tidy files (repo root, Core/, Domain/).
Nothing is modified: fix the code by hand, or silence a false positive with // NOLINT(check-name): reason.

Needs a configured build folder (compile_commands.json); no build and no Developer PowerShell are needed.

Exit code: 0 = nothing that blocks, 1 = an error on a changed line (WarningsAsErrors in .clang-tidy) or a file that
does not compile, 2 = the script could not run.

.EXAMPLE
pwsh tools/tidy.ps1
.EXAMPLE
pwsh tools/tidy.ps1 -Base master
#>
param(
    # Compare with this branch or commit (from the merge base) instead of checking the staged files.
    [string]$Base,
    # Folder that holds compile_commands.json, relative to the repo root.
    [string]$BuildDir = 'build/vcpkg-debug',
    # Files checked at the same time.
    [int]$Jobs = [Math]::Max(1, [int]([Environment]::ProcessorCount / 2))
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
[Console]::OutputEncoding = [Text.UTF8Encoding]::new()

function Stop-Tidy([string]$Message)
{
    [Console]::Error.WriteLine("tidy: $Message")
    exit 2
}

function Invoke-Git
{
    $output = & git -C $script:Root -c core.quotepath=off @args
    if ($LASTEXITCODE -ne 0)
    {
        Stop-Tidy "git $($args -join ' ') failed"
    }
    return $output
}

function Find-ClangTidy
{
    $command = Get-Command clang-tidy -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command)
    {
        return $command.Source
    }
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere)
    {
        return & $vswhere -latest -products * -find 'VC\Tools\Llvm\x64\bin\clang-tidy.exe' | Select-Object -First 1
    }
}

# Relative path (with /) -> set of changed line numbers. The lines are those of the working tree, which is what
# clang-tidy reads, so a staged file with further unstaged edits still gets the right lines.
function Get-ChangedLines
{
    $patterns = '*.cpp', '*.hpp', '*.h'
    if ($Base)
    {
        $from = Invoke-Git merge-base $Base HEAD
        $files = @(Invoke-Git diff --name-only --diff-filter=d $from '--' @patterns)
    }
    else
    {
        $from = 'HEAD'
        $files = @(Invoke-Git diff --cached --name-only --diff-filter=d '--' @patterns)
    }

    $changed = @{}
    if ($files.Count -eq 0)
    {
        return $changed
    }
    $current = $null
    foreach ($line in Invoke-Git diff --no-ext-diff --no-color -U0 --diff-filter=d --src-prefix=a/ --dst-prefix=b/ $from '--' @files)
    {
        if ($line -match '^\+\+\+ b/(.+?)\t?$')
        {
            $current = [Collections.Generic.HashSet[int]]::new()
            $changed[$Matches[1]] = $current
        }
        elseif ($line -match '^@@ -\S+ \+(\d+)(?:,(\d+))? @@')
        {
            $first = [int]$Matches[1]
            $count = $Matches[2] ? [int]$Matches[2] : 1
            for ($number = $first; $number -lt $first + $count; ++$number)
            {
                [void]$current.Add($number)
            }
        }
    }
    return $changed
}

# Repo files included directly by a repo file, resolved the way the CMake targets do (Core/, Domain/, repo root).
$includeCache = @{}
function Get-Includes([string]$File)
{
    if (-not $includeCache.ContainsKey($File))
    {
        $folder = (Split-Path $File) -replace '\\', '/'
        $found = foreach ($match in Select-String -LiteralPath (Join-Path $Root $File) -Pattern '^\s*#\s*include\s*[<"]([^>"]+)[>"]')
        {
            $name = $match.Matches[0].Groups[1].Value
            foreach ($candidate in "$folder/$name", "Core/$name", "Domain/$name", $name)
            {
                if ($repoFiles.Contains($candidate))
                {
                    $candidate
                    break
                }
            }
        }
        $includeCache[$File] = @($found)
    }
    return $includeCache[$File]
}

function Get-IncludeClosure([string]$File)
{
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    $queue = [Collections.Generic.Queue[string]]::new()
    $queue.Enqueue($File)
    while ($queue.Count -gt 0)
    {
        foreach ($include in Get-Includes $queue.Dequeue())
        {
            if ($seen.Add($include))
            {
                $queue.Enqueue($include)
            }
        }
    }
    return , $seen
}

$Root = & git rev-parse --show-toplevel
if ($LASTEXITCODE -ne 0)
{
    Stop-Tidy 'run it inside the repo'
}
$clangTidy = Find-ClangTidy
if (-not $clangTidy)
{
    Stop-Tidy 'clang-tidy not found (install "C++ Clang tools for Windows" in the Visual Studio Installer, or put it on PATH)'
}
$buildPath = [IO.Path]::GetFullPath($BuildDir, $Root)
$databasePath = Join-Path $buildPath 'compile_commands.json'
if (-not (Test-Path $databasePath))
{
    Stop-Tidy "$databasePath not found; configure first (cmake --preset vcpkg-debug) or pass -BuildDir"
}

$changed = Get-ChangedLines
if ($changed.Count -eq 0)
{
    Write-Host 'tidy: no C++ change to check'
    exit 0
}

# The .cpp files the build compiles, relative to the repo root.
$compiled = [Collections.Generic.SortedSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
foreach ($entry in Get-Content $databasePath -Raw | ConvertFrom-Json)
{
    $relative = [IO.Path]::GetRelativePath($Root, $entry.file) -replace '\\', '/'
    if ($relative -notmatch '^(\.\.|[A-Za-z]:|Library/)')
    {
        [void]$compiled.Add($relative)
    }
}
if ($compiled.Count -eq 0)
{
    Stop-Tidy "$databasePath belongs to another checkout"
}
$repoFiles = [Collections.Generic.HashSet[string]]::new([string[]]@(Invoke-Git ls-files '--' '*.cpp' '*.hpp' '*.h'), [StringComparer]::OrdinalIgnoreCase)

# Files to run: the changed .cpp files, then one .cpp for each changed header they do not include.
$units = [Collections.Generic.List[string]]::new()
$covered = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$skipped = [Collections.Generic.List[string]]::new()
foreach ($file in $changed.Keys | Where-Object { $_ -like '*.cpp' } | Sort-Object)
{
    if ($compiled.Contains($file))
    {
        $units.Add($file)
        $covered.UnionWith([string[]]@(Get-IncludeClosure $file))
    }
    else
    {
        $skipped.Add($file)
    }
}
foreach ($header in $changed.Keys | Where-Object { $_ -notlike '*.cpp' } | Sort-Object)
{
    if ($covered.Contains($header))
    {
        continue
    }
    $sameName = [IO.Path]::ChangeExtension($header, '.cpp')
    $candidates = @($compiled | Where-Object { $_ -eq $sameName }) + @($compiled | Where-Object { $_ -ne $sameName })
    $unit = $candidates | Where-Object { (Get-IncludeClosure $_).Contains($header) } | Select-Object -First 1
    if ($unit)
    {
        $units.Add($unit)
        $covered.UnionWith([string[]]@(Get-IncludeClosure $unit))
    }
    else
    {
        $skipped.Add($header)
    }
}

$results = $units | ForEach-Object -ThrottleLimit $Jobs -Parallel {
    $output = & $using:clangTidy -p $using:buildPath --quiet (Join-Path $using:Root $_) 2>&1 | ForEach-Object { "$_" }
    [pscustomobject]@{ File = $_; Output = @($output); ExitCode = $LASTEXITCODE }
}

$errors = 0
$reminders = 0
$reported = [Collections.Generic.HashSet[string]]::new()
foreach ($result in $results | Sort-Object File)
{
    $diagnostics = 0
    foreach ($line in $result.Output)
    {
        if ($line -notmatch '^(?<file>.+?):(?<line>\d+):(?<column>\d+): (?<level>warning|error): (?<message>.+) \[(?<check>[^\]]+)\]$')
        {
            continue
        }
        ++$diagnostics
        $found = $Matches
        $path = [IO.Path]::GetRelativePath($Root, [IO.Path]::GetFullPath($found.file, $buildPath)) -replace '\\', '/'
        $check = $found.check -replace ',-warnings-as-errors$'
        # A file that does not compile is always reported: its other warnings cannot be trusted.
        $broken = $check -like 'clang-diagnostic-error*'
        $lines = $changed[$path]
        if (-not $broken -and -not ($lines -and $lines.Contains([int]$found.line)))
        {
            continue
        }
        $text = "${path}:$($found.line):$($found.column): $($found.level): $($found.message) [$check]"
        if (-not $reported.Add($text))
        {
            continue
        }
        if ($found.level -eq 'error')
        {
            ++$errors
            Write-Host $text -ForegroundColor Red
        }
        else
        {
            ++$reminders
            Write-Host $text -ForegroundColor Yellow
        }
    }
    if ($result.ExitCode -ne 0 -and $diagnostics -eq 0)
    {
        ++$errors
        Write-Host "$($result.File): clang-tidy failed (exit code $($result.ExitCode))" -ForegroundColor Red
        $result.Output | Select-Object -Last 5 | Write-Host
    }
}

foreach ($file in $skipped)
{
    Write-Host "${file}: not checked, no compiled .cpp covers it (configure again if it is new)" -ForegroundColor DarkYellow
}
Write-Host "tidy: $($units.Count) file(s) run, $errors error(s), $reminders reminder(s) on changed lines"
exit ($errors -gt 0 ? 1 : 0)

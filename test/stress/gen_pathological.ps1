# Windows stress pass for arbor — covers the Win32-only paths (junction reparse handling,
# long paths, reserved device names) the POSIX runs never reach. A process exit code other
# than 0 (success) or 1 (clean failure) is a crash.
#   powershell -ExecutionPolicy Bypass -File test/stress/gen_pathological.ps1
$ErrorActionPreference = "Continue"

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
Write-Output "[stress-win] building arbor.exe"
& mingw32-make -C "$repo" *> $null
$arb = Join-Path $repo "arbor.exe"
if (-not (Test-Path $arb)) { Write-Output "[stress-win] build failed"; exit 1 }

$T = Join-Path $env:TEMP "arbor_stress"
if (Test-Path $T) { cmd /c rmdir /s /q "$T" *> $null }
New-Item -ItemType Directory -Force "$T/names" | Out-Null
foreach ($n in @('with space.txt','quote_comma,.csv','-dashlead','uni_test.txt','.hidden')) {
    Set-Content -Path (Join-Path "$T/names" $n) -Value 'x' -NoNewline -ErrorAction SilentlyContinue
}
$deep = "$T/deep"; New-Item -ItemType Directory -Force $deep | Out-Null
$cur = $deep; for ($i=0; $i -lt 240; $i++) { $cur = Join-Path $cur 'a'; New-Item -ItemType Directory -Force $cur -EA SilentlyContinue | Out-Null }
$wide = "$T/wide"; New-Item -ItemType Directory -Force $wide | Out-Null
1..20000 | ForEach-Object { Set-Content -Path (Join-Path $wide "f$_") -Value '' -NoNewline }
New-Item -ItemType Directory -Force "$T/cyc/sub" | Out-Null
Set-Content -Path "$T/cyc/real.txt" -Value 'x' -NoNewline
cmd /c mklink /J "$T\cyc\sub\loop" "$T\cyc" *> $null
cmd /c mklink /J "$T\cyc\sub\side" "$T\cyc\sub" *> $null

$formats = @('tree','markdown','json','yaml','mermaid','html','csv','paths')
$flagsets = @('','-a','-s -t -c -F','--du','--du --dirs-only','-L 2','--prune -i *.txt',
    '--rainbow --color always','--no-lines','--follow-symlinks','--ascii','--bytes -s','--print0')
$targets = @("$T/names","$T/deep","$T/wide","$T/cyc",
    "\\?\$($T -replace '/','\')\names","NUL","$T/does_not_exist_xyz")

$fail = 0; $count = 0
foreach ($tgt in $targets) {
    foreach ($f in $formats) {
        foreach ($fl in $flagsets) {
            $a = @(); if ($fl -ne '') { $a += $fl.Split(' ') }; $a += @('-f',$f,$tgt)
            & $arb @a *> $null
            $rc = $LASTEXITCODE; $count++
            if ($rc -ne 0 -and $rc -ne 1) { Write-Output ("[stress-win] CRASH rc={0} :: arbor {1} -f {2} {3}" -f $rc,$fl,$f,$tgt); $fail = 1 }
        }
    }
}
cmd /c rmdir /s /q "$T" *> $null
Write-Output "[stress-win] ran $count combos, fail=$fail"
exit $fail

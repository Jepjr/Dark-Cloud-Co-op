# coop-detmath: after a link, the exe may take from the C runtime's math library only functions whose answer is exact by
# definition (IEEE 754). Any other (a sine, a power) may round differently on another PC, which desyncs a game between the two:
# it belongs in src\coop\detmath.cpp. The same for the numbers read from text (atof, strtod, strtof).
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Readobj)
$exact = @('__setusermatherr', '_fdopen', 'sqrt', 'fmod', 'remainder', 'floor', 'ceil', 'round', 'trunc', 'lround', 'llround', 'lrint', 'llrint', 'rint',
           'nearbyint', 'nextafter', 'ldexp', 'scalbn', 'frexp', 'modf', 'copysign', 'fmax', 'fmin', 'fabs', 'fma', '_dclass', '_fdclass', '_dsign', '_fdsign')
$math = $false
$bad = foreach ($line in & $Readobj --coff-imports $Exe) {
    if ($line -match '^\s*Name: (\S+)') { $math = $Matches[1] -match 'crt-math|^ucrtbase|^msvcr' }
    elseif ($line -match '^\s*Symbol: (_?ato[fl]dbl|atof|_atof_l|strtod|strtof|strtold|_strto[df]_l)\b') { $Matches[1] }
    elseif ($math -and $line -match '^\s*Symbol: (\S+)' -and ($exact -cnotcontains $Matches[1]) -and ($exact -cnotcontains ($Matches[1] -replace 'f$', ''))) { $Matches[1] }
}
if ($LASTEXITCODE) { throw "llvm-readobj failed on $Exe" }
if ($bad) { throw "the exe takes $($bad -join ', ') from the C runtime: not the same bits on every PC (define it in src\coop\detmath.cpp)" }

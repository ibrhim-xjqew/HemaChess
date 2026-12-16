# Play a fastchess match. Examples:
#   .\tools\match.ps1 -Elo 2000                         # vs Stockfish limited to 2000 Elo
#   .\tools\match.ps1 -Base build\hemachess-base.exe    # new build vs an older build
#   .\tools\match.ps1 -Base build\hemachess-base.exe -Sprt   # SPRT [0, 5] for patch testing
param(
    [int]$Elo = 0,
    [string]$Base = "",
    [string]$Tc = "10+0.1",
    [int]$Rounds = 50,
    [int]$Concurrency = 7,
    [switch]$Sprt,
    [string]$New = ""      # engine under test; default build\hemachess.exe
)
$root = Split-Path $PSScriptRoot -Parent
$new = if ($New) { (Resolve-Path $New).Path } else { "$root\build\hemachess.exe" }
New-Item -ItemType Directory -Force "$root\build\matches" | Out-Null

if ($Base) {
    $opp = @("-engine", "cmd=$((Resolve-Path $Base).Path)", "name=Base")
    $tag = "vs_base"
} else {
    if ($Elo -eq 0) { $Elo = 2000 }
    $opp = @("-engine", "cmd=$root\tools\bin\stockfish.exe", "name=SF$Elo",
             "option.UCI_LimitStrength=true", "option.UCI_Elo=$Elo")
    $tag = "vs_sf$Elo"
}
$extra = @()
if ($Sprt) {
    $Rounds = 5000
    $extra = @("-sprt", "elo0=0", "elo1=5", "alpha=0.05", "beta=0.05")
}

& "$root\tools\bin\fastchess.exe" -engine "cmd=$new" name=Hema @opp `
    -each "tc=$Tc" -openings "file=$root\tools\openings.epd" format=epd order=random `
    -rounds $Rounds -games 2 -repeat -concurrency $Concurrency @extra `
    -pgnout "file=$root\build\matches\$tag.pgn" -config "outname=$root\build\matches\config.json"

# Paid comparison of the stronger model on the first review: three reference styles, several runs each, on B03F07.
#   .\strong-batch.ps1 -Strong gpt-6.3-astra:8:40 [-From 1] [-To 4] [-Cap 5]
param([string]$Strong, [int]$From = 1, [int]$To = 4, [string]$Cap = '5')
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$check = Join-Path $PSScriptRoot '..\agent-check.ps1'
$styles = @{ warm = 'ref-warm.jpg'; minimal = 'ref-living.jpg'; white = 'ref-white.jpg' }
foreach ($n in $From..$To) {
    foreach ($style in 'warm', 'minimal', 'white') {
        $name = "p6-$style-$n"
        if (Test-Path "$root\Saved\Tests\AgentLive\$name\result.json") { continue }
        & $check -Live -Name $name -Project new:b03f07 -Prompt (Join-Path $PSScriptRoot 'living-dining-photo.txt') `
            -Photos "$root\Saved\Tests\AgentLive\$($styles[$style])" -Budget 1 -Cap $Cap -Strong $Strong
    }
}
'STRONG_BATCH_DONE'

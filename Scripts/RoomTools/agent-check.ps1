# Runs the design agent in the game, off screen, and prints the lines that say how it went.
#   .\agent-check.ps1                          offline smoke: recorded answers, no request leaves this computer
#   .\agent-check.ps1 -Live -Name living -Prompt prompts\living.txt [-Project new:b9] [-Photos a.jpg;b.jpg] [-Old] [-Budget 0.10] [-Cap 1]
# -Live sends real, paid requests with the key in ~/.homeform. Saved/Tests/AgentLive/spent.txt adds up what was spent,
# and a run is refused once the total could pass -Cap (USD). -Budget is the most one design may spend.
param([switch]$Live, [string]$Name = 'run', [string]$Prompt, [string]$Project = 'new:b9', [string]$Photos, [switch]$Old, [string]$Cap = '1', [string]$Budget = '0.10', [string]$Strong)
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$ue = Join-Path $env:USERPROFILE 'Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'
$common = "`"$root\HomeformB09.uproject`"", '-game', '-nosound', '-RenderOffscreen', '-ResX=1600', '-ResY=900', '-HomeformDesignSmoke',
    "-HomeformPackRoot=$root\Saved\model-packs", '-unattended', '-stdout'
if ($Live) {
    $more = '-HomeformAgentLive', "-HomeformLiveName=$Name", "-HomeformLivePrompt=$((Resolve-Path $Prompt).Path)", "-HomeformLiveProject=$Project", "-HomeformLiveCap=$Cap", "-HomeformLiveBudget=$Budget"
    if ($Photos) { $more += "-HomeformLivePhotos=$Photos" }
    if ($Old) { $more += '-HomeformLiveOld' }
    # -Strong model:in:out sends the first review of each zone to a stronger model at that price per million tokens.
    if ($Strong) { $more += "-HomeformLiveStrong=$Strong" }
} else { $more = '-HomeformFurnishSmoke', '-HomeformReviewSmoke', '-HomeformNordicSmoke', '-HomeformAgentSmoke', '-HomeformRemoteSmoke' }
$p = Start-Process $ue -Wait -PassThru -ArgumentList ($common + $more)
"exit=$($p.ExitCode)"
Get-Content "$root\Saved\Logs\HomeformB09.log" | Select-String 'HOMEFORM_AGENT|HOMEFORM_REMOTE|HOMEFORM_LIVE|FURNISH_COMPLETE|Fatal error|DESIGN_FAILED' |
    ForEach-Object { $_.Line.Substring([Math]::Min(30, $_.Line.Length)) }
'AGENT_CHECK_DONE'

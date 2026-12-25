# Worktrees have no .local of their own: the scripts take the game data of the main worktree.
# Include with:  . (Join-Path $PSScriptRoot "machine.ps1")
function Get-MainWorktree([string]$Repo) {
	$common = (& git -C $Repo rev-parse --path-format=absolute --git-common-dir 2>$null)
	if ($common) { return Split-Path -Parent $common }
	return $Repo
}

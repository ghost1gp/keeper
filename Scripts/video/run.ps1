param([string]$Expr)
Add-Type -ReferencedAssemblies System.Drawing -Path "$PSScriptRoot\ana.cs"
Invoke-Expression $Expr

# Espejo de SOLO CODIGO (sin Content, imagenes ni video) en GitHub: git dir aparte (.git-code) con la lista blanca en
# .git-code/info/exclude. Hace commit con el mensaje del ultimo commit del repo principal y empuja a origin/main.
# Lo llama el hook post-commit del repo principal; nunca falla el commit principal.
$ErrorActionPreference = "Continue"
$root = "D:\Unreal Projects\keeper"; Set-Location $root
$g = @("--git-dir=$root\.git-code")
$msg = git log -1 --format=%B 2>$null
git @g add -A 2>$null | Out-Null
git @g diff --cached --quiet 2>$null
if ($LASTEXITCODE -ne 0) {
    if (-not $msg) { $msg = "Sync de codigo" }
    git @g commit -q -m $msg 2>$null | Out-Null
}
git @g push -q origin main 2>$null

# Espejo de SOLO CODIGO (sin Content, imagenes ni video) en GitHub: git dir aparte (.git-code) con la lista blanca en
# .git-code/info/exclude. Hace commit con el mensaje del ultimo commit del repo principal y empuja a origin/main.
# Lo llama el hook post-commit del repo principal; nunca falla el commit principal.
$root = "D:\Unreal Projects\keeper"
Set-Location $root
$msg = git log -1 --format=%B 2>$null
Remove-Item Env:GIT_INDEX_FILE, Env:GIT_PREFIX, Env:GIT_EXEC_PATH -ErrorAction SilentlyContinue # dentro del hook git hereda el indice del repo principal
$env:GIT_DIR = "$root\.git-code"
$env:GIT_WORK_TREE = $root
$env:GIT_TERMINAL_PROMPT = "0"
git add -A 2>$null | Out-Null
git diff --cached --quiet 2>$null
if ($LASTEXITCODE -ne 0) {
    if (-not $msg) { $msg = "Sync de codigo" }
    git commit -q -m "$msg" 2>$null | Out-Null
}
git push -q origin main 2>$null | Out-Null
exit 0

@echo off
setlocal DisableDelayedExpansion

cd /d "%~dp0"
if errorlevel 1 goto :failed

set "COMMIT_MSG="
set /p "COMMIT_MSG=Commit message: "
if not defined COMMIT_MSG (
    echo Commit message cannot be empty.
    exit /b 1
)

git add -A -- . ":(exclude,glob)token.txt" ":(exclude,glob)**/token.txt"
if errorlevel 1 goto :failed

git diff --cached --quiet
if errorlevel 1 goto :commit

echo No new changes to commit; pushing existing commits.
goto :push

:commit
git commit -m "%COMMIT_MSG%"
if errorlevel 1 goto :failed


:push
echo [1/5] Encoding PAT...

for /f "delims=" %%A in ('powershell -NoProfile -Command "[Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes(('x-access-token:' + $env:GITHUB_TOKEN)))"') do set "GITHUB_AUTH=%%A"

if not defined GITHUB_AUTH (
    echo Failed to encode GitHub token.
    goto :failed
)

set "GIT_TERMINAL_PROMPT=0"
set "GIT_CONFIG_COUNT=1"
set "GIT_CONFIG_KEY_0=http.extraheader"
set "GIT_CONFIG_VALUE_0=AUTHORIZATION: basic %GITHUB_AUTH%"

echo [2/5] Stashing changes...
git stash push --include-untracked -m "Auto-push temporary stash"
echo Stash exit code: %errorlevel%

echo [3/5] Pulling remote changes...
git pull --rebase origin master
if errorlevel 1 goto :failed

echo [4/5] Restoring stashed changes...
git stash pop
if errorlevel 1 goto :failed

echo [5/5] Pushing changes...
git push origin master
if errorlevel 1 goto :failed

echo Push completed.
exit /b 0

:failed
echo Commit or push failed. Review the Git output above.
exit /b 1

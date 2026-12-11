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
git push origin master
if errorlevel 1 goto :failed

echo Push completed.
exit /b 0

:failed
echo Commit or push failed. Review the Git output above.
exit /b 1
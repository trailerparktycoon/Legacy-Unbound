#!/bin/sh
# Enable the tracked hooks for this clone (from Git Bash on Windows).
git config core.hooksPath tools/hooks
echo "Hooks enabled from tools/hooks."

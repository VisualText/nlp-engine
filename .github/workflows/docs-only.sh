#!/bin/bash
# docs-only.sh: read a list of changed files, one per line, and say whether
# any of them can change a build. Prints "code=false" if all are documents,
# else "code=true", for a workflow's $GITHUB_OUTPUT. An empty list, or one as
# long as GitHub ever returns (3000), counts as code: when unsure, build.
set -euo pipefail
files=$(cat)
count=$(printf '%s' "$files" | grep -c . || true)
if [ "$count" -gt 0 ] && [ "$count" -lt 3000 ] \
  && ! printf '%s\n' "$files" | grep -qvE '^(docs/.*|images/.*|[^/]+\.md|LICENSE|READ\.txt)$'; then
  echo "code=false"
else
  echo "code=true"
fi

#!/usr/bin/env bash
# Shows, for every git submodule: what you're on now, what the tracked branch
# is at upstream, how far behind you are, and the newest release tag.
# Read-only: it fetches, but never checks out or changes anything.
#
# Usage: run from anywhere inside the superproject.
#   ./submodule_versions.sh

set -uo pipefail

root=$(git rev-parse --show-toplevel) || exit 1
cd "$root"

printf '%-28s %-10s %-34s %-10s %-12s %-8s %s\n' \
    "SUBMODULE" "BRANCH" "CURRENT" "UPSTREAM" "BEHIND" "AHEAD" "NEWEST TAG"
printf '%.0s-' {1..130}; echo

git config -f .gitmodules --get-regexp '^submodule\..*\.path$' |
while read -r key path; do
    name=${key#submodule.}
    name=${name%.path}
    short=$(basename "$path")

    if [ ! -e "$path/.git" ]; then
        printf '%-28s not initialised (run: git submodule update --init)\n' "$short"
        continue
    fi

    (
        cd "$path" || exit

        # Branch: the one pinned in .gitmodules, else the remote's default branch.
        branch=$(git config -f "$root/.gitmodules" --get "submodule.$name.branch" 2>/dev/null)
        if [ -z "$branch" ]; then
            branch=$(git ls-remote --symref origin HEAD 2>/dev/null |
                     sed -n 's@^ref: refs/heads/\(.*\)[[:space:]]HEAD$@\1@p')
        fi

        git fetch --quiet --tags origin "$branch" 2>/dev/null

        current=$(git describe --tags --always HEAD 2>/dev/null)
        upstream=$(git rev-parse --short "origin/$branch" 2>/dev/null || echo "?")

        if git rev-parse --verify --quiet "origin/$branch" >/dev/null; then
            behind=$(git rev-list --count "HEAD..origin/$branch")
            ahead=$(git rev-list --count "origin/$branch..HEAD")
        else
            behind="?"; ahead="?"
        fi

        # Newest tag by version number (ignores alpha/beta/rc/preview tags).
        newest_tag=$(git tag --list --sort=-v:refname |
                     grep -viE 'alpha|beta|rc|pre|preview' | head -1)

        printf '%-28s %-10s %-34s %-10s %-12s %-8s %s\n' \
            "$short" "$branch" "$current" "$upstream" "$behind" "$ahead" "${newest_tag:-none}"
    )
done
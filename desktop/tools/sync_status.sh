#!/usr/bin/env bash
# Shows how each sim repo (on feat/desktop-sim) compares with the real folder's branch.
# Read-only: it changes nothing, it only prints the commands to run.
# Run from anywhere: bash desktop/tools/sync_status.sh

sim_root="$(cd "$(dirname "$0")/../../.." && pwd)"
sim_branch=feat/desktop-sim

for repo in "$sim_root/usb_teensy_clocker" "$sim_root"/my_libraries/*/; do
	repo="${repo%/}"
	[ -e "$repo/.git" ] || continue
	name="$(basename "$repo")"

	# the real folder is the repo's main worktree: the first one listed
	real="$(git -C "$repo" worktree list --porcelain | sed -n '1s/^worktree //p')"
	real_branch="$(git -C "$real" branch --show-current)"
	if [ -z "$real_branch" ]; then
		echo "$name: real folder isn't on a branch, skipped"
		continue
	fi

	read -r sim_ahead real_ahead < <(git -C "$repo" rev-list --left-right --count "$sim_branch...$real_branch")
	if [ "$sim_ahead" = 0 ] && [ "$real_ahead" = 0 ]; then
		echo "$name: in step ($real_branch)"
		continue
	fi

	if git -C "$repo" merge-tree --write-tree "$sim_branch" "$real_branch" >/dev/null 2>&1; then
		merge="merges cleanly"
	else
		merge="MERGE CONFLICT"
	fi
	dirty_real="$(git -C "$real" status --porcelain --untracked-files=no | wc -l)"

	echo "$name: sim has $sim_ahead new, $real_branch has $real_ahead new, $merge, $dirty_real uncommitted in real folder"
	if [ "$real_ahead" != 0 ]; then
		echo "    sim  <- real:  cd \"$repo\" && git merge $real_branch"
	fi
	if [ "$sim_ahead" != 0 ]; then
		echo "    real <- sim:   cd \"$real\" && git merge --ff-only $sim_branch   (after the line above, if any)"
	fi
done

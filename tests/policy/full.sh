#!/usr/bin/env bash
set -euo pipefail
[[ $EUID == 0 && $SUDO_UID -gt 0 && $SUDO_GID -gt 0 ]]
[[ $(readlink /proc/self/ns/mnt) != "$(readlink /proc/1/ns/mnt)" ]]
[[ $(findmnt -n -o PROPAGATION /) == private ]]
root=$1
[[ -d $root && ! -L $root && $root == /tmp/tmp.* ]]
mount -t tmpfs -o "size=4m,nr_inodes=512,nodev,nosuid,noexec,mode=0700,uid=$SUDO_UID,gid=$SUDO_GID" kahaf-recovery "$root/bounded"
trap 'umount "$root/bounded"' EXIT
setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs "$root/full" "$root/bounded"

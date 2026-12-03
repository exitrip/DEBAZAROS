#!/bin/sh
# dzroot.sh - the read-only root and boot file systems (2026-11-30; /boot
# since 2026-12-02; ROADMAP.md section 10). debaz-firstboot makes / and
# /boot read-only from the second boot of a card on (fstab option ro), when
# the data partition /data is mounted.
#
#   dzroot.sh               status: / and /boot now, at boot (fstab), keep-rw flag
#   sudo dzroot.sh rw       / and /boot read-write NOW, until the next boot
#                           (make install, pkgpush, pushfonts call this)
#   sudo dzroot.sh ro       / and /boot read-only NOW (sync first; fails while
#                           a program has a file there open for writing)
#   sudo dzroot.sh boot-rw  read-write at every boot (flag /data/debaz/root-rw
#                           + fstab; also rw now)
#   sudo dzroot.sh boot-ro  read-only from the next boot (removes the flag)
#
# Writable with / read-only: /data (settings, shows), /media/debaz (media),
# /tmp, /run, /var/log, /var/volatile; /var/lib, /var/cache, /var/spool,
# /srv are tmpfs copies (Yocto volatile-binds), so what is written there is
# lost at the next boot. /boot (FAT: BOOT.BIN, uImage, system.dtb,
# uEnv.txt) is written only by debaz-mac.sh -w, which remounts it itself.
set -u
FSTAB=${DZ_FSTAB:-/etc/fstab}
FLAG=${DZ_DATA:-/data}/debaz/root-rw
MNTS="/ /boot"

# same rule as debaz-firstboot.sh fstab_root: the options of / and /boot -> ro | defaults
fstab_root() {	# ro|rw file
	awk -v w="$1" 'BEGIN { OFS = "\t" }
		!/^[[:space:]]*#/ && ($2 == "/" || $2 == "/boot") {
			n = split($4, o, ","); s = ""
			for (i = 1; i <= n; i++)
				if (o[i] != "ro" && o[i] != "rw" && o[i] != "defaults")
					s = s (s ? "," : "") o[i]
			$4 = (w == "ro" ? "ro" : "defaults") (s ? "," s : "")
		}
		{ print }' "$2"
}
now() {		# mount point -> ro | rw | - (not mounted)
	awk -v m="$1" '$2 == m && $1 != "rootfs" { split($4, o, ","); r = o[1] } END { print r ? r : "-" }' /proc/mounts
}
atboot() {	# mount point -> ro | rw | - (no fstab line)
	awk -v m="$1" '!/^[[:space:]]*#/ && $2 == m { n = split($4, o, ","); r = "rw"
		for (i = 1; i <= n; i++) if (o[i] == "ro") r = "ro" } END { print r ? r : "-" }' "$FSTAB"
}
need_root() { [ "$(id -u)" = 0 ] || { echo "dzroot: run with sudo" >&2; exit 1; }; }
remount1() {	# mount point, ro|rw
	m=$(now "$1")
	[ "$m" = - ] || [ "$m" = "$2" ] && return 0	# not mounted, or already so
	[ "$2" = ro ] && sync
	mount -o remount,"$2" "$1" && return 0
	echo "dzroot: remount $2 $1 failed" >&2
	[ "$2" = ro ] && echo "  a program has a file in $1 open for writing (fuser -vm $1)" >&2
	return 1
}
remount() {	# ro|rw: every mount point; fails if one fails
	rc=0
	for p in $MNTS; do remount1 "$p" "$1" || rc=1; done
	return $rc
}
set_fstab() {	# ro|rw
	new=$(fstab_root "$1" "$FSTAB") || exit 1
	[ "$new" = "$(cat "$FSTAB")" ] && return 0
	remount1 / rw || exit 1
	printf '%s\n' "$new" > "$FSTAB.dz" && mv "$FSTAB.dz" "$FSTAB" && sync
}

case ${1:-status} in
status)
	for p in $MNTS; do
		printf '%-6s now: %s   at boot: %s\n' "$p" "$(now "$p")" "$(atboot "$p")"
	done
	echo "fstab:  $FSTAB"
	if [ -e "$FLAG" ]; then echo "keep rw: yes ($FLAG)"; else echo "keep rw: no"; fi
	mountpoint -q /var/lib && echo "/var/lib: tmpfs copy (lost at the next boot)" ;;
rw)	need_root; remount rw && echo "/ and /boot read-write until the next boot" ;;
ro)	need_root; remount ro && echo "/ and /boot read-only" ;;
boot-rw)
	need_root; set_fstab rw
	mkdir -p "$(dirname "$FLAG")" 2>/dev/null && touch "$FLAG" ||
		echo "dzroot: cannot write $FLAG (no /data?): debaz-firstboot sets ro again at the next boot" >&2
	remount rw && echo "/ and /boot read-write, also at every boot" ;;
boot-ro)
	need_root; rm -f "$FLAG"; set_fstab ro
	echo "/ and /boot read-only from the next boot (now: / $(now /), /boot $(now /boot); sudo dzroot.sh ro = at once)" ;;
-h|--help|help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//' ;;
*)	echo "usage: dzroot.sh [status|rw|ro|boot-rw|boot-ro]" >&2; exit 2 ;;
esac

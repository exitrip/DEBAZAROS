#!/bin/sh
# debaz-firstboot.sh - per-card setup at boot (2026-10-28; ROADMAP.md
# section 10). Run by debaz-firstboot.service at every boot, as root; every
# step first checks whether it is already done, so later boots cost ~0.1 s.
#
#   1. Partitions in the free space after the root (only with >= 2 GiB free;
#      1 MiB aligned):  p3 DEBAZDATA  ext4, 256 MB  -> /data
#                       p4 DEBAZMEDIA exFAT, rest   -> /media/debaz
#      (sfdisk --append + partx -a: no reboot)
#   2. /etc/fstab lines by label, nofail (a missing partition never stops
#      the boot); exFAT with uid/gid of the media user, so debazd (root) and
#      dzweb (ebaz) can both write
#   3. Media folders img/ movies/ audio/ in /media/debaz; files in the old
#      folders /home/ebaz/{img,movies,audio} move there and the old paths
#      become symlinks. Without the partition (no free space, e.g. a card
#      whose root was grown by hand) /media/debaz is a folder on the root.
#   4. Read-only root (2026-11-30; /boot too since 2026-12-02): with the
#      data partition mounted, the fstab lines of / and /boot get "ro" (from
#      the next boot on; the reboot of step
#      5 on a new card). Before that, while / is still writable: the
#      machine-id and the ssh host keys, so they stay the same at every
#      boot. /data/debaz/root-rw = keep / read-write (sudo dzroot.sh
#      boot-rw). With / read-only, /var/lib, /var/cache, /var/spool and
#      /srv are tmpfs copies (Yocto volatile-binds: they bind only when
#      /var/lib cannot be written), /tmp and /var/log are tmpfs already.
#   5. The MAC: debaz-mac.sh --firstboot (reboots once if it writes one)
#
# Overrides for tests (e.g. a loop device): DZ_DISK (/dev/mmcblk0), DZ_PART
# (partition name prefix, default ${DZ_DISK}p), DZ_MEDIA, DZ_DATA, DZ_FSTAB,
# DZ_HOME (/home/ebaz), DZ_USER (ebaz), DZ_NOMAC=1 (skip step 5), DZ_NORO=1 (skip step 4),
# DZ_NOMOUNT=1 (make and format partitions, but no fstab and no mounts).
set -u
DISK=${DZ_DISK:-/dev/mmcblk0}
PART=${DZ_PART:-${DISK}p}
MEDIA=${DZ_MEDIA:-/media/debaz}
DATA=${DZ_DATA:-/data}
FSTAB=${DZ_FSTAB:-/etc/fstab}
HOMED=${DZ_HOME:-/home/ebaz}
USR=${DZ_USER:-ebaz}
DATA_MB=256
MIN_FREE=$((2 * 1024 * 1024 * 2))	# sectors: 2 GiB

PATH=/usr/sbin:/usr/bin:/sbin:/bin
log() { echo "debaz-firstboot: $*"; }
uid=$(id -u "$USR" 2>/dev/null || echo 0)
gid=$(id -g "$USR" 2>/dev/null || echo 0)

# ---- 1. partitions ---------------------------------------------------------------
part_n() {	# number of partitions in the table
	sfdisk -d "$DISK" 2>/dev/null | grep -c "^$DISK"
}
make_parts() {
	n=$(part_n)
	if [ "$n" -ge 3 ]; then
		return 0			# done before (or someone else's layout)
	fi
	if [ "$n" -ne 2 ]; then
		log "unexpected partition table ($n partitions): no new partitions"
		return 0
	fi
	# end of p2, from the table: start + size (sectors)
	set -- $(sfdisk -d "$DISK" | sed -n "s|^${PART}2 *: *start= *\([0-9]*\), *size= *\([0-9]*\).*|\1 \2|p")
	[ $# -eq 2 ] || { log "cannot read partition 2"; return 0; }
	end2=$(($1 + $2))
	total=$(blockdev --getsz "$DISK")
	free=$((total - end2))
	if [ "$free" -lt "$MIN_FREE" ]; then
		log "$((free / 2048)) MiB free after the root: media stays on the root ($MEDIA)"
		return 0
	fi
	s3=$(( (end2 + 2047) / 2048 * 2048 ))
	z3=$((DATA_MB * 2048))
	s4=$(( (s3 + z3 + 2047) / 2048 * 2048 ))
	log "new partitions: data ${DATA_MB} MiB at $s3, media $(( (total - s4) / 2048 )) MiB at $s4"
	printf 'start=%s, size=%s, type=83\nstart=%s, type=7\n' "$s3" "$z3" "$s4" |
		sfdisk --append --no-reread "$DISK" > /dev/null 2>&1
	partx -a -n 3:4 "$DISK" 2>/dev/null || partx -u "$DISK"
	sleep 1
	[ -b "${PART}3" ] && [ -b "${PART}4" ] || { log "kernel does not see the new partitions"; return 1; }
	mkfs.ext4 -q -F -L DEBAZDATA "${PART}3" || { log "mkfs.ext4 failed"; return 1; }
	mkfs.exfat -n DEBAZMEDIA "${PART}4" > /dev/null || { log "mkfs.exfat failed"; return 1; }
	log "formatted ${PART}3 (DEBAZDATA, ext4) and ${PART}4 (DEBAZMEDIA, exFAT)"
}

# ---- 2. fstab + mounts -------------------------------------------------------------
add_fstab() {	# label line
	grep -q "^LABEL=$1 " "$FSTAB" 2>/dev/null && return 0
	echo "$2" >> "$FSTAB"
	log "fstab: $2"
}
mounts() {
	[ "${DZ_NOMOUNT:-0}" = 1 ] && return 0
	if blkid -L DEBAZDATA > /dev/null 2>&1; then
		add_fstab DEBAZDATA "LABEL=DEBAZDATA $DATA ext4 defaults,nofail,x-systemd.device-timeout=10 0 2"
		mkdir -p "$DATA"
		mountpoint -q "$DATA" || mount "$DATA" || log "mount $DATA failed"
		# persistent settings + shows (sw/lib/dz_path.h)
		mountpoint -q "$DATA" && mkdir -p "$DATA/debaz" "$DATA/shows"
	fi
	if blkid -L DEBAZMEDIA > /dev/null 2>&1; then
		add_fstab DEBAZMEDIA "LABEL=DEBAZMEDIA $MEDIA exfat uid=$uid,gid=$gid,fmask=0133,dmask=0022,nofail,x-systemd.device-timeout=10 0 0"
		mkdir -p "$MEDIA"
		mountpoint -q "$MEDIA" || mount "$MEDIA" || log "mount $MEDIA failed"
	fi
}

# ---- 3. media folders --------------------------------------------------------------
folders() {
	mkdir -p "$MEDIA"
	mkdir -p "$MEDIA/scripts" "$MEDIA/soundfonts"	# LuaJIT scripts (debazd /lua), large SF2 soundfonts
	mountpoint -q "$MEDIA" || chown "$uid:$gid" "$MEDIA/scripts" "$MEDIA/soundfonts" 2>/dev/null
	# example Lua scripts of the image (/usr/share/debaz/scripts), only into
	# an empty scripts folder: a reflash keeps the card's own scripts
	if [ -d /usr/share/debaz/scripts ] && [ -z "$(ls -A "$MEDIA/scripts" 2>/dev/null)" ]; then
		cp /usr/share/debaz/scripts/*.lua "$MEDIA/scripts/" 2>/dev/null &&
			log "example scripts -> $MEDIA/scripts"
		mountpoint -q "$MEDIA" || chown "$uid:$gid" "$MEDIA/scripts"/*.lua 2>/dev/null
	fi
	for k in img movies audio; do
		mkdir -p "$MEDIA/$k"
		mountpoint -q "$MEDIA" || chown "$uid:$gid" "$MEDIA" "$MEDIA/$k" 2>/dev/null
		old=$HOMED/$k
		if [ -L "$old" ]; then
			continue			# done before
		fi
		if [ -d "$old" ]; then
			n=$(find "$old" -mindepth 1 -maxdepth 1 | wc -l)
			if [ "$n" -gt 0 ]; then
				log "moving $n file(s) from $old to $MEDIA/$k"
				# mv: a rename on the same file system, else copy + delete
				find "$old" -mindepth 1 -maxdepth 1 -exec mv -f {} "$MEDIA/$k/" \;
			fi
			rmdir "$old" 2>/dev/null || { log "$old not empty: left as it is"; continue; }
		fi
		ln -s "$MEDIA/$k" "$old"
		chown -h "$uid:$gid" "$old" 2>/dev/null
	done
	# sprite sigils of the image (recipe debaz-sigils, /usr/share/debaz/img):
	# once per media folder (marker), missing names only: a reflash or a
	# deleted sigil never overwrites or brings back the card's own files
	if [ -d /usr/share/debaz/img ] && [ ! -e "$MEDIA/.debaz-sigils" ]; then
		cp -n /usr/share/debaz/img/*.png "$MEDIA/img/" 2>/dev/null &&
			log "sigils -> $MEDIA/img"
		touch "$MEDIA/.debaz-sigils"
		mountpoint -q "$MEDIA" || chown "$uid:$gid" "$MEDIA/img"/sigil-*.png 2>/dev/null
	fi
	# example shows of the image (/usr/share/debaz/shows: passthrough =
	# both outputs at unity gain): only show folders that do not exist yet
	if [ -d /usr/share/debaz/shows ] && [ -d "$DATA/shows" ]; then
		for sh in /usr/share/debaz/shows/*/; do
			n=$(basename "$sh")
			[ -e "$DATA/shows/$n" ] && continue
			cp -r "$sh" "$DATA/shows/$n" && chown -R "$uid:$gid" "$DATA/shows/$n" &&
				log "show $n -> $DATA/shows"
		done
	fi
}


# ---- 4. read-only root -------------------------------------------------------------
# the options of the fstab lines of / and /boot -> ro (read-only) or defaults
# (read-write); other options stay. Prints the new fstab (same rule in
# dzroot.sh). /boot (FAT, the line comes from wic) is written only by
# debaz-mac.sh -w (uEnv.txt), which remounts it; read-only, a power cut
# leaves no dirty FAT (2026-12-02).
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
rootro() {
	[ "${DZ_NORO:-0}" = 1 ] && return 0
	# no data partition = no writable place for settings and shows: stay rw
	if [ "${DZ_NOMOUNT:-0}" != 1 ] && ! mountpoint -q "$DATA"; then
		return 0
	fi
	want=ro
	[ -e "$DATA/debaz/root-rw" ] && want=rw
	new=$(fstab_root "$want" "$FSTAB") || return 0
	[ "$new" = "$(cat "$FSTAB")" ] && return 0		# done before
	if [ ! -w / ] && [ "$FSTAB" = /etc/fstab ]; then	# root-rw set on a read-only root
		mount -o remount,rw / || { log "remount rw failed: fstab unchanged"; return 0; }
	fi
	if [ "$want" = ro ] && [ "$FSTAB" = /etc/fstab ]; then
		# identity that must not change at every boot, while / can be written
		[ -s /etc/machine-id ] || systemd-machine-id-setup > /dev/null 2>&1 ||
			log "machine-id: systemd-machine-id-setup failed"
		if command -v ssh-keygen > /dev/null && [ ! -e /etc/ssh/ssh_host_ed25519_key ]; then
			ssh-keygen -A > /dev/null 2>&1 && log "ssh host keys made" || log "ssh-keygen -A failed"
		fi
	fi
	printf '%s\n' "$new" > "$FSTAB.dz" && mv "$FSTAB.dz" "$FSTAB" && sync &&
		log "/ and /boot are read-$([ $want = ro ] && echo only || echo write) from the next boot ($FSTAB)"
}

make_parts
mounts
folders
rootro
if [ "${DZ_NOMAC:-0}" != 1 ] && [ -x /usr/sbin/debaz-mac.sh ]; then
	/usr/sbin/debaz-mac.sh --firstboot
fi
exit 0

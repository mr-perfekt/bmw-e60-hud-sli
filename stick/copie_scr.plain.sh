#!/bin/ksh
# Installs, updates or removes the speed limit plugin on a BMW CIC from a USB
# stick. The unit's script launcher runs copie_scr.sh from the stick's root
# (encoded, see tools/copiescr.py) when the stick is attached, with the stick's
# mount point as the argument.
#
# - LIM/ on the stick, with SpeedLimit.so, .xml and .manifest: those files go
#   to /mnt/EFS_RO/Hmi/data/ro/Plugins/LIM where they differ. If one fails, the
#   folder is removed again: no plugin is better than half of one.
# - NOLIMIT.TXT on the stick: that folder is deleted.
#
# Before the first install from a stick, the whole flash, /dev/fs0 (128 MB),
# is copied raw to LIMBACKUP/fs0.img on it; without that copy nothing is
# installed. With a programmer it puts the unit back as it was. It also holds
# the owner's data (the persistence partitions): keep it private.
#
# The flash filesystem is made writable only for the change and read-only
# again right after it. Only when the flash changed is the unit restarted, by
# ending HmiMain: the root application then resets the unit. Left in after the
# restart, the stick finds nothing to change and does not restart it again.
#
# Every run appends its report to LIMLOG.TXT on the stick, and copies the
# plugin's own log, /mnt/hbdebug/limit/plugin.log, to LIMPLUGIN.TXT.
#
# A new version removes the plugin's strikes (src/plugin.cpp), so that one that
# had switched itself off tries again.
#
# The unit's coding is only read, with its own codingtool: REMOTE_HMI, which
# plugins need, and SPEEDLIMIT_INFO. Each call is stopped after 20 s.
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
USB=/fs/usb0
[ -n "$1" ] && [ -d "$1" ] && USB=$1
EFS=/mnt/EFS_RO
DST=$EFS/Hmi/data/ro/Plugins/LIM
FILES="SpeedLimit.so SpeedLimit.xml SpeedLimit.manifest"
BACKUP=LIMBACKUP
DATA=/mnt/hbdebug/limit
RESTART=0

flush() { sync 2>/dev/null; /bin/sync 2>/dev/null; }
writable() { mount -uw $EFS || mount -u -w /dev/fs0p3 $EFS; }
readonly_again() { flush; mount -ur $EFS || mount -u -r /dev/fs0p3 $EFS; flush; }

[ -d "$USB" ] || exit 0
exec >> "$USB/LIMLOG.TXT" 2>&1 || exit 80
echo "== speed limit plugin stick, at $USB"
date
pidin info 2>&1 | head -4

# Runs codingtool with the arguments given, ended after 20 s. No arithmetic or
# kill -0 (not sure on the unit's shell): a file marks the end.
coding() {
    DONE=/tmp/limit_coding.done
    rm -f $DONE
    ( codingtool "$@"; echo > $DONE ) &

    for N in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
        [ -f $DONE ] && break
        sleep 1
    done

    if [ ! -f $DONE ]; then
        slay -f codingtool > /dev/null 2>&1
        echo "codingtool $* did not end in 20 s: ended" >&2
    fi

    rm -f $DONE
}

read_coding() {
    if ! whence codingtool > /dev/null; then
        echo "no codingtool on this unit"
        return
    fi

    ls -l $(whence codingtool)
    echo "coding, read only:"
    coding get gHMI fREMOTE_HMI 2>&1
    coding get gEXBOX fSPEEDLIMIT_INFO 2>&1
}

backup_flash() {
    if [ -f "$USB/$BACKUP/fs0.img" ]; then
        echo "flash backup on the stick already"
        return 0
    fi

    mkdir -p "$USB/$BACKUP"
    echo "copying /dev/fs0 to $BACKUP/fs0.img"
    flush

    # Through a temporary name, so an interrupted copy never counts as a backup.
    if cp /dev/fs0 "$USB/$BACKUP/fs0.part" && mv "$USB/$BACKUP/fs0.part" "$USB/$BACKUP/fs0.img"; then
        ls -l "$USB/$BACKUP/fs0.img"
        flush
        return 0
    fi

    rm -f "$USB/$BACKUP/fs0.part"
    echo "FAILED: no flash backup, nothing installed"
    return 1
}

install_files() {
    TODO=
    for F in $FILES; do
        cmp -s "$USB/LIM/$F" "$DST/$F" || TODO="$TODO $F"
    done

    if [ -z "$TODO" ]; then
        echo "installed already, the same files"
        return 0
    fi

    backup_flash || return 1
    WAS_THERE=0
    [ -d "$DST" ] && WAS_THERE=1
    writable || { echo "FAILED: the flash filesystem did not become writable, nothing changed"; return 1; }
    mkdir -p "$DST"
    OK=1

    for F in $TODO; do
        rm -f "$DST/$F.new"
        if cp "$USB/LIM/$F" "$DST/$F.new" && cmp -s "$USB/LIM/$F" "$DST/$F.new" &&
            chmod 555 "$DST/$F.new" && mv -f "$DST/$F.new" "$DST/$F"; then
            echo "installed $F"
        else
            echo "FAILED: $F"
            OK=0
            break
        fi
    done

    if [ "$OK" = 0 ]; then
        rm -rf "$DST"
        echo "removed $DST again"
        RESTART=$WAS_THERE
    else
        RESTART=1
        rm -f $DATA/strikes
    fi

    readonly_again
}

remove_files() {
    if [ ! -d "$DST" ]; then
        echo "not installed, nothing to remove"
        return 0
    fi

    writable || { echo "FAILED: the flash filesystem did not become writable, nothing changed"; return 1; }
    rm -rf "$DST"
    [ -d "$DST" ] && echo "FAILED: $DST is still there" || echo "removed $DST"
    RESTART=1
    readonly_again
}

read_coding

if [ -f "$USB/NOLIMIT.TXT" ]; then
    remove_files
elif [ -d "$USB/LIM" ]; then
    MISSING=
    for F in $FILES; do
        [ -f "$USB/LIM/$F" ] || MISSING="$MISSING $F"
    done
    if [ -n "$MISSING" ]; then
        echo "FAILED: not on the stick:$MISSING"
    else
        install_files
    fi
else
    echo "neither LIM/ nor NOLIMIT.TXT on the stick: nothing to do"
fi

ls -l "$DST" 2>&1
df -k $EFS 2>&1
df -k /mnt/hbdebug 2>&1
ls -l $DATA 2>&1
[ -f $DATA/strikes ] && echo "strikes on record: HmiMain ended soon after the first drawing"

if [ -f $DATA/plugin.log ]; then
    cp $DATA/plugin.log "$USB/LIMPLUGIN.TXT" && echo "plugin log copied to LIMPLUGIN.TXT"
else
    echo "no plugin log at $DATA/plugin.log"
fi

if [ "$RESTART" = 1 ]; then
    echo "restarting the unit: ending HmiMain"
    flush
    slay -f HmiMain > /dev/null 2>&1
else
    echo "no restart"
fi

flush

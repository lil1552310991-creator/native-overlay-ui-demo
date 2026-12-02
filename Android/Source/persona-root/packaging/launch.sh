#!/system/bin/sh
set -eu
export PATH=/system/bin:/system/xbin
umask 077
die() { printf '%s\n' "$*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || die '请在 MT 中选择 Root 执行。'
case "$(getprop ro.product.cpu.abilist64)" in *arm64-v8a*) ;; *) die '需要 ARM64 Android。';; esac
awk '$2=="/dev" && $3=="tmpfs" && $4 !~ /(^|,)noexec(,|$)/ {ok=1} END {exit !ok}' /proc/mounts || die '此设备的内存目录不支持本包；未改用手机存储。'
command -v flock >/dev/null || die '此设备缺少 flock，未解包。'
base=/dev/persona-island-mt-@TAG@
cl=dev.persona.overlay.RootHost
mkdir -m 700 "$base" 2>/dev/null || :
[ -d "$base" ] && [ ! -L "$base" ] && [ "$(stat -c '%u:%a' "$base")" = 0:700 ] || die '临时目录不安全。'
same() {
    case "$1" in ''|*[!0-9]*) return 1;; esac
    if [ -f "$2/child.pid" ]; then
        [ "$1" = "$(cat "$2/child.pid")" ] && kill -0 "$1" 2>/dev/null
        return
    fi
    [ -r "/proc/$1/cmdline" ] && [ "$(tr '\000' ' ' < "/proc/$1/cmdline")" = "app_process /system/bin $cl $2 " ];
}
confirm_start() {
    for i in 1 2 3 4 5 6 7 8; do
        sleep 1
        kill -0 "$worker" 2>/dev/null || die '进程启动时已结束，启动器未请求关闭。'
        if same "$(cat "$dir/pid" 2>/dev/null || :)" "$dir"; then echo '悬浮窗进程已启动。再次执行本文件即可关闭并清理。'; return; fi
    done
    echo '启动状态暂未确认；未要求进程退出。如已看到窗口，请继续使用，无需再次执行。'
}
main() {
    flock -n 9 || die '另一次启停正在进行，请稍后重试。'
    for dir in "$base"/run.??????; do
        [ -d "$dir" ] && [ ! -L "$dir" ] || continue
        pid=$(cat "$dir/pid" 2>/dev/null || :)
        if same "$pid" "$dir"; then
            : > "$dir/stop"
            for i in 1 2 3 4 5 6 7 8; do
                sleep 1
                [ -d "$dir" ] || { echo '已关闭，本次解包已清理。'; return; }
                if ! same "$pid" "$dir" && (flock -n 8 && rm -rf "$dir") 8<"$dir"; then echo '已关闭并清理。'; return; fi
            done
            die '已请求关闭，尚未确认清理。'
        fi
        # A live supervisor owns the lease even before the host publishes its PID.
        (flock -n 8 && rm -rf "$dir") 8<"$dir" || die '上一次启动或退出尚未完成，请稍后重试。'
    done
    procs=$(ps -A -o PID,ARGS) || die '无法检查旧版进程。'
    if printf '%s\n' "$procs" | awk -v c="$cl" '$2=="app_process" && $4==c {seen=1} END {exit !seen}'; then die '请先用旧版入口关闭正在运行的悬浮窗。'; fi
    dir=$(mktemp -d "$base/run.XXXXXX")
    pending=$dir
    trap '[ -z "$pending" ] || rm -rf "$pending"' EXIT
    trap 'exit 1' HUP INT TERM
    echo '正在内存中解包……'
    tail -c @BYTES@ "$0" | base64 -d > "$dir/archive.tgz"
    [ "$(sha256sum "$dir/archive.tgz" | cut -d ' ' -f 1)" = '@HASH@' ] || die '文件不完整，未启动。'
    tar -xzf "$dir/archive.tgz" -C "$dir"
    rm "$dir/archive.tgz"
    # Hand off deletion before dispatch; an interrupted handoff is swept on next launch.
    pending=
    nohup /system/bin/sh -c '
        set -eu
        d=$1; cl=$2
        flock -n 8 || exit 1
        trap '\''rm -rf "$d"'\'' EXIT
        export CLASSPATH="$d/root-host.jar"
        /system/bin/app_process /system/bin "$cl" "$d" &
        child=$!
        printf "%s\n" "$child" > "$d/child.pid"
        wait "$child"
    ' sh "$dir" "$cl" 8<"$dir" 9<&- </dev/null >/dev/null 2>&1 &
    worker=$!
    confirm_start
}
main 9<"$base"
exit 0

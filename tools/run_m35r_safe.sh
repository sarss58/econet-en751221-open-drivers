#!/bin/sh
set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

MODEM_IP="${MODEM_IP:-192.168.1.1}"

if [ "${CONFIRM_LIVE_MAIN:-0}" != "1" ]; then
	echo "HATA: Guvenlik kilidi aktif! Bu betik ANA MODEMDE (${MODEM_IP}) canli VDSL2 testi yapar." >&2
	echo "Calistirmak icin: CONFIRM_LIVE_MAIN=1 $0 [modul_yolu] [log_yolu]" >&2
	exit 1
fi

SSH_KEY="${SSH_KEY:-}"
SSH_OPTS="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 -o BatchMode=yes"
if [ -n "$SSH_KEY" ]; then
	SSH_OPTS="-i ${SSH_KEY} ${SSH_OPTS}"
fi

MAIN_HOST="root@${MODEM_IP}"
MOD_PATH="${1:-${REPO_ROOT}/drivers/econet-dmt-open/src/econet_dmt_open.ko}"
TS="$(date +%Y%m%d_%H%M%S)"
OUT_LOG="${2:-${REPO_ROOT}/logs/m35r_vdsl2_${TS}.txt}"
TMP_REMOTE="/tmp/econet_dmt_open.ko"

if [ ! -f "$MOD_PATH" ]; then
	echo "HATA: Modul dosyasi bulunamadi: ${MOD_PATH}" >&2
	exit 1
fi

OUT_PARENT="$(dirname "$OUT_LOG")"
mkdir -p "$OUT_PARENT" || {
	echo "HATA: Log ust dizini olusturulamadi: ${OUT_PARENT}" >&2
	exit 1
}

if [ -e "$OUT_LOG" ]; then
	echo "HATA: Log dosyasi zaten mevcut, uzerine yazilmiyor: ${OUT_LOG}" >&2
	exit 1
fi

echo "=== 1. Ana modem (${MAIN_HOST}) panic ayarlari, showtime (0x20) bekleme ve rmmod ==="
if ! ssh $SSH_OPTS "$MAIN_HOST" "sh -s" <<'PRE_EOF'
set -u

echo 5 > /proc/sys/kernel/panic
echo 1 > /proc/sys/kernel/panic_on_oops
p="$(cat /proc/sys/kernel/panic)"
po="$(cat /proc/sys/kernel/panic_on_oops)"
echo "panic=${p} panic_on_oops=${po}"
if [ "$p" != "5" ] || [ "$po" != "1" ]; then
	echo "HATA: panic/panic_on_oops ayari dogrulanamadi!" >&2
	exit 1
fi

if lsmod | grep -q '^ecnt_dmt_612[[:space:]]'; then
	echo "ecnt_dmt_612 yuklu: /proc/ecnt_dsl/status icinde link_state: 0x20 bekleniyor (maks 45 sn)..."
	i=0
	READY=0
	while [ "$i" -lt 45 ]; do
		if [ -r /proc/ecnt_dsl/status ] && grep -Eq 'link_state:[[:space:]]*0x20([[:space:]]|$)' /proc/ecnt_dsl/status; then
			READY=1
			echo "link_state: 0x20 saglandi (${i}. sn)."
			break
		fi
		sleep 1
		i=$((i + 1))
	done
	if [ "$READY" -ne 1 ]; then
		echo "HATA: 45 sn icinde link_state: 0x20 saglanmadi! Guvenlik icin rmmod YAPILMADI." >&2
		exit 1
	fi
else
	echo "Bilgi: ecnt_dmt_612 yuklu degil, 0x20 bekleme adimi atlandi."
fi

if lsmod | grep -q '^econet_ptm[[:space:]]'; then
	echo "Kaldiriliyor: econet_ptm"
	if ! rmmod econet_ptm; then
		echo "HATA: econet_ptm rmmod basarisiz!" >&2
		exit 1
	fi
fi

if lsmod | grep -q '^ecnt_dmt_612[[:space:]]'; then
	echo "Kaldiriliyor: ecnt_dmt_612"
	if ! rmmod ecnt_dmt_612; then
		echo "HATA: ecnt_dmt_612 rmmod basarisiz!" >&2
		exit 1
	fi
fi

sleep 1
echo "--- lsmod dogrulama ---"
if lsmod | grep -Eq '^(ecnt_dmt_612|econet_dmt_open)[[:space:]]'; then
	echo "HATA: ecnt_dmt_612 veya econet_dmt_open hala yuklu!" >&2
	lsmod | grep -E '^(ecnt_dmt_612|econet_dmt_open)[[:space:]]' >&2
	exit 1
fi
echo "lsmod dogrulandi: ecnt_dmt_612/econet_dmt_open yuklu degil."
PRE_EOF
then
	echo "HATA: On hazirlik/guvenlik kontrolleri basarisiz. Modul yuklenmedi." >&2
	exit 1
fi

echo "=== 2. Modul gonderiliyor: ${MOD_PATH} -> ${TMP_REMOTE} ==="
if ! ssh $SSH_OPTS "$MAIN_HOST" "cat > ${TMP_REMOTE} && ls -l ${TMP_REMOTE}" < "$MOD_PATH"; then
	echo "HATA: Modul ana modeme kopyalanamadi!" >&2
	exit 1
fi

echo "=== 3. m35r_vdsl2_stock_cd1 calistiriliyor -> ${OUT_LOG} ==="
if [ -e "$OUT_LOG" ]; then
	echo "HATA: Log dosyasi zaten mevcut, uzerine yazilmiyor: ${OUT_LOG}" >&2
	exit 1
fi

(
	set -C
	: > "$OUT_LOG"
) || {
	echo "HATA: Log dosyasi guvenli bicimde olusturulamadi: ${OUT_LOG}" >&2
	exit 1
}

CLEANUP_OPEN_VAL="${CLEANUP_OPEN:-0}"
if ! ssh $SSH_OPTS "$MAIN_HOST" "CLEANUP_OPEN=${CLEANUP_OPEN_VAL} sh -s" >> "$OUT_LOG" 2>&1 <<'TEST_EOF'
set -u

dmesg -c >/dev/null 2>&1 || true

if ! insmod /tmp/econet_dmt_open.ko allow_hw_write=1 use_dt=1; then
	echo "HATA: insmod basarisiz! /tmp/econet_dmt_open.ko siliniyor." >&2
	rm -f /tmp/econet_dmt_open.ko
	dmesg -c
	exit 1
fi

DBG="/sys/kernel/debug/econet_dmt_open/m2_cmd"
if [ ! -e "$DBG" ]; then
	echo "HATA: debugfs dosyasi bulunamadi: ${DBG}" >&2
	if [ "${CLEANUP_OPEN:-0}" = "1" ]; then
		rmmod econet_dmt_open || echo "UYARI: econet_dmt_open rmmod basarisiz!" >&2
	fi
	rm -f /tmp/econet_dmt_open.ko
	dmesg -c
	exit 1
fi

echo ">>> CMD: m35r_vdsl2_stock_cd1"
if ! echo m35r_vdsl2_stock_cd1 > "$DBG"; then
	echo "HATA: m35r_vdsl2_stock_cd1 komutu yazilamadi!" >&2
	if [ "${CLEANUP_OPEN:-0}" = "1" ]; then
		rmmod econet_dmt_open || echo "UYARI: econet_dmt_open rmmod basarisiz!" >&2
	fi
	rm -f /tmp/econet_dmt_open.ko
	dmesg -c
	exit 1
fi

echo ">>> M35R_DMESG:"
dmesg -c

if [ "${CLEANUP_OPEN:-0}" = "1" ]; then
	echo "=== CLEANUP_OPEN=1: econet_dmt_open kaldiriliyor ==="
	rmmod econet_dmt_open || echo "UYARI: econet_dmt_open rmmod basarisiz!" >&2
	rm -f /tmp/econet_dmt_open.ko
fi
TEST_EOF
then
	echo "HATA: Canli M35R testi hata kodu ile sonlandi. Log: ${OUT_LOG}" >&2
	echo "Not: Test sonrasi stok hatta donmek icin modemi reboot edin."
	exit 1
fi

echo "=== Test tamamlandi. Log: ${OUT_LOG} ($(wc -l < "$OUT_LOG") satir) ==="
echo "Not: Test sonrasi stok hatta donmek icin modemi reboot edin."
exit 0

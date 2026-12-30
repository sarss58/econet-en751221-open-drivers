#!/bin/sh
set -u

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

AP_IP="${AP_IP:-}"
if [ -z "$AP_IP" ]; then
	echo "HATA: AP_IP ortam degiskeni zorunludur!" >&2
	echo "Kullanim: AP_IP=<test_ap_ip> CONFIRM_AP_GATE=1 $0 [modul_yolu]" >&2
	exit 2
fi

if [ "${CONFIRM_AP_GATE:-0}" != "1" ]; then
	echo "HATA: Guvenlik kilidi aktif! Bu betik AP modemde (${AP_IP}) test modulu yukler." >&2
	echo "Calistirmak icin: AP_IP=${AP_IP} CONFIRM_AP_GATE=1 $0 [modul_yolu]" >&2
	exit 1
fi

SSH_KEY="${SSH_KEY:-}"
SSH_OPTS="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 -o BatchMode=yes"
if [ -n "$SSH_KEY" ]; then
	SSH_OPTS="-i ${SSH_KEY} ${SSH_OPTS}"
fi

AP_HOST="root@${AP_IP}"
MOD_PATH="${1:-${REPO_ROOT}/drivers/econet-dmt-open/src/econet_dmt_open.ko}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/logs}"
TS="$(date +%Y%m%d_%H%M%S)"
OUT_LOG="${OUT_DIR}/ap_gate_${TS}.txt"
TMP_REMOTE="/tmp/econet_dmt_open.ko"
REMOTE_DIRTY=0

if [ ! -f "$MOD_PATH" ]; then
	echo "HATA: Modul dosyasi bulunamadi: ${MOD_PATH}" >&2
	exit 1
fi

mkdir -p "$OUT_DIR" || {
	echo "HATA: Cikti dizini olusturulamadi: ${OUT_DIR}" >&2
	exit 1
}

if [ -e "$OUT_LOG" ]; then
	echo "HATA: Log dosyasi zaten mevcut, uzerine yazilmiyor: ${OUT_LOG}" >&2
	exit 1
fi

cleanup() {
	if [ "$REMOTE_DIRTY" -eq 1 ]; then
		echo "=== [TRAP] AP modem temizligi yapiliyor ==="
		ssh $SSH_OPTS "$AP_HOST" "sh -s" <<'CLEAN_EOF' || true
if lsmod | grep -q '^econet_dmt_open[[:space:]]'; then
	rmmod econet_dmt_open || echo "UYARI: econet_dmt_open rmmod basarisiz!" >&2
fi
rm -f /tmp/econet_dmt_open.ko
CLEAN_EOF
		REMOTE_DIRTY=0
	fi
}

trap cleanup EXIT INT TERM

echo "=== 1. AP modem (${AP_HOST}) on kontrol ve panic ayarlari ==="
if ! ssh $SSH_OPTS "$AP_HOST" "sh -s" <<'PRE_EOF'
set -u

if lsmod | grep -q '^ecnt_dmt_612[[:space:]]'; then
	echo "UYARI: AP modemde ecnt_dmt_612 aktif olarak yuklu!"
else
	echo "Bilgi: AP modemde ecnt_dmt_612 yuklu degil."
fi

if [ -r /proc/net/dev ]; then
	awk '
		NR > 2 {
			line = $0
			sub(/:/, " : ", line)
			split(line, f, /[[:space:]]+/)
			i = (f[1] == "" ? 2 : 1)
			iface = f[i]
			if (iface ~ /^(phy|wlan)/) {
				rx_b = f[i+2] + 0
				rx_p = f[i+3] + 0
				tx_b = f[i+10] + 0
				tx_p = f[i+11] + 0
				if (iface ~ /^phy/) {
					print "AG: " iface " rx_bytes=" rx_b " rx_pkts=" rx_p " tx_bytes=" tx_b " tx_pkts=" tx_p
					if (rx_b > 0 || tx_b > 0 || rx_p > 0 || tx_p > 0) {
						phy_active = 1
					}
				} else if (rx_b > 0 || tx_b > 0 || rx_p > 0 || tx_p > 0) {
					print "AG(bilgi): " iface " rx_bytes=" rx_b " tx_bytes=" tx_b
				}
			}
		}
		END {
			if (phy_active == 1) {
				print "UYARI: AP modemde phy* arayuzlerinde aktif trafik mevcut!"
			}
		}
	' /proc/net/dev
fi

echo 5 > /proc/sys/kernel/panic
echo 1 > /proc/sys/kernel/panic_on_oops
p="$(cat /proc/sys/kernel/panic)"
po="$(cat /proc/sys/kernel/panic_on_oops)"
echo "panic=${p} panic_on_oops=${po}"
if [ "$p" != "5" ] || [ "$po" != "1" ]; then
	echo "HATA: panic/panic_on_oops ayari dogrulanamadi!" >&2
	exit 1
fi

for mod in econet_ptm ecnt_dmt_612 econet_dmt_open; do
	if lsmod | grep -q "^${mod}[[:space:]]"; then
		echo "Kaldiriliyor: ${mod}"
		if ! rmmod "$mod"; then
			echo "HATA: ${mod} rmmod basarisiz!" >&2
			exit 1
		fi
	else
		echo "Yuklu degil (gecildi): ${mod}"
	fi
done

sleep 1
echo "--- lsmod dogrulama ---"
if lsmod | grep -Eq '^(econet_ptm|ecnt_dmt_612|econet_dmt_open)[[:space:]]'; then
	echo "HATA: Kaldirilmasi gereken moduller hala yuklu:" >&2
	lsmod | grep -E '^(econet_ptm|ecnt_dmt_612|econet_dmt_open)[[:space:]]' >&2
	exit 1
fi
echo "lsmod temiz."
PRE_EOF
then
	echo "HATA: AP modem on hazirlik / rmmod asamasinda hata olustu." >&2
	exit 1
fi

echo "=== 2. Modul gonderiliyor: ${MOD_PATH} -> ${TMP_REMOTE} ==="
REMOTE_DIRTY=1
if ! ssh $SSH_OPTS "$AP_HOST" "cat > ${TMP_REMOTE} && ls -l ${TMP_REMOTE}" < "$MOD_PATH"; then
	echo "HATA: Modul AP modeme kopyalanamadi!" >&2
	exit 1
fi

echo "=== 3. m35r_dry_regtest calistiriliyor -> ${OUT_LOG} ==="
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

if ! ssh $SSH_OPTS "$AP_HOST" "sh -s" >> "$OUT_LOG" 2>&1 <<'TEST_EOF'
set -u

dmesg -c >/dev/null 2>&1 || true

if ! insmod /tmp/econet_dmt_open.ko allow_hw_write=1 use_dt=1; then
	echo "HATA: insmod basarisiz!" >&2
	dmesg -c
	exit 1
fi

DBG="/sys/kernel/debug/econet_dmt_open/m2_cmd"
if [ ! -e "$DBG" ]; then
	echo "HATA: debugfs dosyasi bulunamadi: ${DBG}" >&2
	dmesg -c
	exit 1
fi

echo ">>> CMD: m35r_dry_regtest"
if ! echo m35r_dry_regtest > "$DBG"; then
	echo "HATA: m35r_dry_regtest komutu yazilamadi!" >&2
	dmesg -c
	exit 1
fi

echo ">>> AP_GATE_DMESG:"
dmesg -c
TEST_EOF
then
	cat "$OUT_LOG"
	echo "HATA: Uzak AP gate testi hata kodu ile sonlandi. Log: ${OUT_LOG}" >&2
	exit 1
fi

cat "$OUT_LOG"

echo "=== 4. Sonuc dogrulamasi ==="
if ! grep -q 'M35R_DRY_PASS' "$OUT_LOG"; then
	echo "HATA: dmesg ciktisinda M35R_DRY_PASS bulunamadi! Log: ${OUT_LOG}" >&2
	exit 1
fi

echo "BASARILI: M35R_DRY_PASS dogrulandi. Log: ${OUT_LOG}"
exit 0

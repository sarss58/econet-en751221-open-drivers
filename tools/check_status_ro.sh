#!/bin/sh
set -u

MODEM_IP="${MODEM_IP:-192.168.1.1}"
AP_IP="${AP_IP:-}"
SSH_KEY="${SSH_KEY:-}"

SSH_OPTS="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 -o BatchMode=yes"
if [ -n "$SSH_KEY" ]; then
	SSH_OPTS="-i ${SSH_KEY} ${SSH_OPTS}"
fi

RC=0

check_device() {
	label="$1"
	host="$2"
	is_ap="$3"

	echo "============================================================"
	echo "CIHAZ: ${label} (${host}) [SALT-OKUNUR]"
	echo "============================================================"

	if ! ssh $SSH_OPTS "root@${host}" "IS_AP=${is_ap} sh -s" <<'REMOTE_EOF'
set -u

echo "--- uptime ---"
uptime

echo "--- uname -a ---"
uname -a

echo "--- lsmod (dmt/ptm/ecnt) ---"
lsmod | grep -E 'dmt|ptm|ecnt' || echo "(ilgili modul yuklu degil)"

echo "--- /proc/ecnt_dsl/status ---"
if [ -r /proc/ecnt_dsl/status ]; then
	grep -E 'link_state|rate|snr|SNR|att|mode|status|state' /proc/ecnt_dsl/status || cat /proc/ecnt_dsl/status
else
	echo "(okunamadi: /proc/ecnt_dsl/status mevcut degil)"
fi

echo "--- kernel panic ayarlari ---"
p="$(cat /proc/sys/kernel/panic 2>/dev/null || echo '?')"
po="$(cat /proc/sys/kernel/panic_on_oops 2>/dev/null || echo '?')"
echo "panic=${p} panic_on_oops=${po}"

echo "--- /tmp/*.ko artik kontrolu ---"
ls -la /tmp/*.ko 2>/dev/null || echo "(yok)"

echo "--- free -m ---"
free -m 2>/dev/null || free

echo "--- df -h /tmp /overlay ---"
df -h /tmp /overlay 2>/dev/null || df -h /tmp

if [ "${IS_AP:-0}" = "1" ]; then
	echo "--- AP ag sayaclari (/proc/net/dev: phy*/wlan*/lan*) ---"
	if [ -r /proc/net/dev ]; then
		awk '
			NR > 2 {
				line = $0
				sub(/:/, " : ", line)
				split(line, f, /[[:space:]]+/)
				i = (f[1] == "" ? 2 : 1)
				iface = f[i]
				if (iface ~ /^(phy|wlan|lan)/) {
					rx_b = f[i+2] + 0
					rx_p = f[i+3] + 0
					tx_b = f[i+10] + 0
					tx_p = f[i+11] + 0
					print iface ": rx_bytes=" rx_b " rx_pkts=" rx_p " tx_bytes=" tx_b " tx_pkts=" tx_p
					if (rx_b > 0 || tx_b > 0 || rx_p > 0 || tx_p > 0) {
						active = 1
					}
				}
			}
			END {
				if (active == 1) {
					print "UYARI: AP modemde aktif Wi-Fi/LAN trafigi mevcut!"
				} else {
					print "AP Wi-Fi/LAN arayuzlerinde aktif trafik sayaci gorunmuyor."
				}
			}
		' /proc/net/dev
	else
		echo "(okunamadi: /proc/net/dev mevcut degil)"
	fi
fi
REMOTE_EOF
	then
		echo "HATA: ${label} (${host}) SSH baglantisi veya durum okuma basarisiz!" >&2
		RC=1
	fi
}

check_device "Ana Modem" "$MODEM_IP" "0"
echo ""
if [ -n "$AP_IP" ]; then
	check_device "AP Modem" "$AP_IP" "1"
else
	echo "Bilgi: AP_IP tanimli degil, AP modem kontrolu atlandi."
	echo "AP kontrolu icin: AP_IP=<test_ap_ip> $0"
fi

exit "$RC"

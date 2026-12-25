#!/usr/bin/env bash
# Remove the Dissidia spectator server.  ./uninstall.sh user [--purge-data]   |   sudo ./uninstall.sh root
# Replay uploads: sudo ./setup_replays.sh remove (first).
# Env as in install.sh (INSTALL_PREFIX, SKIP_SYSTEMD=1, SITE_NAME, APACHE_DIR, WEBROOT).
set -euo pipefail
PREFIX="${INSTALL_PREFIX:-$HOME}"
LIB="$PREFIX/.local/lib/dissidia_spectate"; DATA="$PREFIX/.local/share/dissidia_spectate"; UNIT="$PREFIX/.config/systemd/user/dissidia-spectate.service"
SITE="${SITE_NAME:-dissidia.schindlershadow.com}"; APACHE="${APACHE_DIR:-/etc/apache2}"; WEBROOT="${WEBROOT:-/var/www/dissidia}"
case "${1:-}" in
  user)
    if [ "${SKIP_SYSTEMD:-0}" != 1 ]; then
      systemctl --user disable --now dissidia-spectate 2>/dev/null || true
    fi
    rm -f "$UNIT"; rm -rf "$LIB"
    [ "${SKIP_SYSTEMD:-0}" = 1 ] || systemctl --user daemon-reload
    if [ "${2:-}" = "--purge-data" ]; then rm -rf "$DATA"; echo "removed $DATA (config, database, stored matches)"; else echo "kept $DATA (database + config); --purge-data deletes it"; fi
    echo "removed service and $LIB" ;;
  root)
    [ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
    a2dissite "$SITE" 2>/dev/null || true
    rm -f "$APACHE/sites-available/$SITE.conf"; rm -rf "$WEBROOT"
    apache2ctl configtest && systemctl reload apache2
    echo "removed vhost. The certificate still lists $SITE; to drop it:  certbot certificates ; certbot --cert-name schindlershadow.duckdns.org --expand -d <names without $SITE>"
    echo "By hand: remove the DNS CNAME and the UDP 27610 router forward." ;;
  *) echo "usage: $0 user [--purge-data] | root"; exit 2 ;;
esac

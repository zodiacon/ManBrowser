#!/bin/sh
# build_release_db.sh - builds the mandb.sqlite that the releases ship, in a fresh Ubuntu container:
#
#     docker run --rm -v "$PWD:/src" -w /src ubuntu:26.04 sh tools/build_release_db.sh out
#
# writes out/mandb.sqlite and out/mandb.zip. As root, in a throwaway system: it changes dpkg's settings and installs
# packages (tools/release-packages.txt), so it won't run outside a container. The GitHub workflow
# .github/workflows/database.yml runs it for each release.
#
# NO_INSTALL=1 skips the packages: the pages the system has, as they are (to try the rest anywhere).

set -eu
out=${1:-out}
here=$(cd "$(dirname "$0")" && pwd)

if [ "${NO_INSTALL:-}" != 1 ]; then
	if [ ! -f /.dockerenv ] && [ ! -f /run/.containerenv ]; then
		echo "build_release_db.sh changes the system: run it in a container (or with NO_INSTALL=1)" >&2
		exit 1
	fi
	export DEBIAN_FRONTEND=noninteractive

	# Docker's Ubuntu image is minimized: dpkg leaves out every package's man pages. Keep them from now on
	rm -f /etc/dpkg/dpkg.cfg.d/excludes
	apt-get update -q
	apt-get upgrade -y -q

	# the packages wanted, those the distro has
	have=""
	for p in $(sed -e 's/#.*//' -e '/^[[:space:]]*$/d' "$here/release-packages.txt"); do
		if apt-cache show "$p" >/dev/null 2>&1; then
			have="$have $p"
		else
			echo "note: no package $p" >&2
		fi
	done
	# shellcheck disable=SC2086
	apt-get install -y -q --no-install-recommends python3 groff-base mandoc $have

	# and the image's own packages again, now with their pages (one by one if they don't all go)
	pkgs=$(dpkg-query -W -f '${binary:Package}\n')
	# shellcheck disable=SC2086
	if ! apt-get install -y -q --reinstall --no-install-recommends $pkgs; then
		for p in $pkgs; do
			apt-get install -y -q --reinstall --no-install-recommends "$p" >/dev/null 2>&1 ||
				echo "note: $p not reinstalled" >&2
		done
	fi
fi

mkdir -p "$out"
python3 "$here/build_mandb.py" -o "$out/mandb.sqlite"
python3 - "$out" <<'EOF'
import os, sqlite3, sys, zipfile
out = sys.argv[1]
db = sqlite3.connect(os.path.join(out, 'mandb.sqlite'))
meta = dict(db.execute('SELECT key, value FROM meta'))
db.close()
with zipfile.ZipFile(os.path.join(out, 'mandb.zip'), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    z.write(os.path.join(out, 'mandb.sqlite'), 'mandb.sqlite')
print('%s pages, %s aliases, from %s' % (meta['pages'], meta['aliases'], meta.get('os', '?')))
EOF
ls -l "$out"

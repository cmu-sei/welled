#!/bin/bash
#	Copyright 2026 Carnegie Mellon University. All Rights Reserved.
#
#	NO WARRANTY. THIS CARNEGIE MELLON UNIVERSITY AND SOFTWARE ENGINEERING
#	INSTITUTE MATERIAL IS FURNISHED ON AN "AS-IS" BASIS. CARNEGIE MELLON
#	UNIVERSITY MAKES NO WARRANTIES OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
#	AS TO ANY MATTER INCLUDING, BUT NOT LIMITED TO, WARRANTY OF FITNESS FOR
#	PURPOSE OR MERCHANTABILITY, EXCLUSIVITY, OR RESULTS OBTAINED FROM USE OF
#	THE MATERIAL. CARNEGIE MELLON UNIVERSITY DOES NOT MAKE ANY WARRANTY OF
#	ANY KIND WITH RESPECT TO FREEDOM FROM PATENT, TRADEMARK, OR COPYRIGHT
#	INFRINGEMENT.
#
#	Released under a GNU GPL 2.0-style license, please see license.txt or
#	contact permission@sei.cmu.edu for full terms.
#
#	[DISTRIBUTION STATEMENT A] This material has been approved for public
#	release and unlimited distribution.  Please see Copyright notice for
#	non-US Government use and distribution. Carnegie Mellon® and CERT® are
#	registered in the U.S. Patent and Trademark Office by Carnegie Mellon
#	University.
#
#	DM17-0952
#
# Fail when the release version differs between the files that carry it.
# The reference is VERSION in src/Makefile; DEBIAN/control and
# contrib/welled.spec must take the version from the build (placeholder or macro).
set -u
cd "$(dirname "$0")/.." || exit 1

status=0
ref=$(sed -n 's/^VERSION=\([0-9][0-9.]*\)$/\1/p' src/Makefile)
if [ -z "$ref" ]; then
	echo "Error: cannot find VERSION= in src/Makefile"
	exit 1
fi
echo "Reference version (src/Makefile VERSION): $ref"

# check <file> <description> <value found>
check() {
	if [ "$3" = "$ref" ]; then
		echo "ok       $1 ($2): $3"
	else
		echo "MISMATCH $1 ($2): '${3:-<not found>}' != $ref"
		status=1
	fi
}

check src/Makefile VERSION_STR "$(sed -n 's/^VERSION_STR="\\"\([0-9][0-9.]*\)\\""$/\1/p' src/Makefile)"
check Makefile PKG_RELEASE "$(sed -n 's/^PKG_RELEASE:=\([0-9][0-9.]*\)$/\1/p' Makefile)"
check CHANGELOG "first entry" "$(sed -n '1s/^\([0-9][0-9.]*\) - .*/\1/p' CHANGELOG)"
# doxygen -u writes the value unquoted, so accept it either way
check Doxyfile PROJECT_NUMBER "$(sed -n 's/^PROJECT_NUMBER *= *"\?\([0-9][0-9.]*\)"\?$/\1/p' Doxyfile)"
# Android.mk sets welled_version once per module; all of them must match
for v in $(sed -n 's/^welled_version := *\([0-9][0-9.]*\)$/\1/p' Android.mk); do
	check Android.mk welled_version "$v"
done
for f in man/*.8; do
	check "$f" "version in header" "$(grep -m1 -oE 'version [0-9]+\.[0-9]+\.[0-9]+' "$f" | cut -d' ' -f2)"
done

# The packaging templates must not carry a literal version of their own
if grep -qE '^Version:[[:space:]]*[0-9]' contrib/welled.spec; then
	echo "MISMATCH contrib/welled.spec: literal Version, use %{version}"
	status=1
else
	echo "ok       contrib/welled.spec: no literal version"
fi
if ! grep -q '^Version: VERSION$' DEBIAN/control; then
	echo "MISMATCH DEBIAN/control: Version must be the VERSION placeholder"
	status=1
else
	echo "ok       DEBIAN/control: VERSION placeholder"
fi

if [ "$status" -ne 0 ]; then
	echo "Version check FAILED"
else
	echo "Version check passed"
fi
exit "$status"

#!/bin/sh
# Host test for the setup app's copy of the saves before an uninstall (SaveCopy.java). Needs a JDK, no Android SDK.
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/save_copy_test.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
java -m jdk.compiler/com.sun.tools.javac.Main -d "$tmp/classes" "$here/../setup/java/org/psprecomp/setup/SaveCopy.java" "$here/TestSaveCopy.java"
java -cp "$tmp/classes" TestSaveCopy "$tmp/work"

#!/usr/bin/env python3
"""Deletes the files and folders given as arguments (setup: an extra that is turned off or redone). Missing paths are fine."""
import os, shutil, sys

def main():
    for p in sys.argv[1:]:
        if os.path.isdir(p) and not os.path.islink(p):
            print("Removing", p, flush=True)
            shutil.rmtree(p, ignore_errors=True)
        elif os.path.lexists(p):
            os.remove(p)
    return 0

if __name__ == "__main__":
    sys.exit(main())

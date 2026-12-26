"""Python on Windows reads and prints text in the PC's code page. The recompiler and the compilers print UTF-8: on a Japanese Windows (cp932) one
character that page does not have ended the install (issue #261), and files with other letters in their paths were misread."""
import os
import subprocess
import sys


def restart():
    """Call first in a script's __main__: on Windows, runs it again in Python's UTF-8 mode, which child Pythons inherit. Does nothing elsewhere."""
    if os.name == "nt" and not sys.flags.utf8_mode:
        sys.stdout.flush()
        sys.exit(subprocess.call([sys.executable] + sys.argv, env=dict(os.environ, PYTHONUTF8="1")))

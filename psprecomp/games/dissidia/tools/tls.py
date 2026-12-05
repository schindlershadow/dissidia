"""HTTPS for the tools (update check, downloads): the system's trusted roots PLUS the Mozilla CA bundle shipped next to this file
(cacert.pem, from certifi 2026.11.20). Python's ssl only reads the roots already in the Windows store, and Windows adds most roots
on demand (when a browser first meets one), so an old or rarely updated Windows 10 PC can lack GitHub's root:
"CERTIFICATE_VERIFY_FAILED ... unable to get local issuer certificate". Refresh: replace cacert.pem with a newer certifi's."""
import os
import ssl

CAFILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cacert.pem")
_ctx = None


def context():
    global _ctx
    if _ctx is None:
        ctx = ssl.create_default_context()   # the system's roots (Windows store / OpenSSL paths)
        if os.path.isfile(CAFILE):
            try:
                ctx.load_verify_locations(cafile=CAFILE)   # added to them, never instead of them
            except (OSError, ssl.SSLError):
                pass
        _ctx = ctx
    return _ctx

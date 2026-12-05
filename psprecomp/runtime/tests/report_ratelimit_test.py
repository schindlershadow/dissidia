# Unit test of the report service's rate limits: normal and automatic desync reports have separate budgets.
import importlib.util, os, sys
here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("report_service", os.path.join(here, "../../tools/report_service/report_service.py"))
rs = importlib.util.module_from_spec(spec); spec.loader.exec_module(rs)
ip = "1.2.3.4"
assert [rs.rate_ok(ip) for _ in range(4)] == [True] * 3 + [False]                      # normal: 3 per hour
assert rs.DESYNC_PER_IP_HOUR >= 3 * rs.PER_IP_HOUR and rs.DESYNC_PER_IP_DAY >= 3 * rs.PER_IP_DAY and rs.DESYNC_ALL_DAY >= 3 * rs.ALL_DAY
assert [rs.rate_ok(ip, True) for _ in range(rs.DESYNC_PER_IP_HOUR + 1)] == [True] * rs.DESYNC_PER_IP_HOUR + [False]   # desync budget untouched by the normal one
assert not rs.rate_ok(ip)                                                                # and normal untouched by desync
assert rs.rate_ok("5.6.7.8") and rs.rate_ok("5.6.7.8", True)                             # other IPs have their own
print("ok")

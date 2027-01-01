"""test_monitor.py - who may send a command through pa_monitor's page. No unit, this PC only.

  python tools/monitor/test_monitor.py
"""
import http.client
import os
import sys
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pa_monitor as pm  # noqa: E402

srv = pm.ThreadingHTTPServer(("127.0.0.1", 0), pm.Page)
threading.Thread(target=srv.serve_forever, daemon=True).start()
port, bad = srv.server_address[1], 0


def post(what, headers, want):
    global bad
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    c.request("POST", "/cmd", '{"scpi":"OUTP ON"}', headers)
    got = c.getresponse().status
    c.close()
    sent, pm.cmdq[:] = len(pm.cmdq), []
    good = got == want and sent == (want == 200)
    bad += not good
    print("%s %s: %d, %d sent" % ("PASS" if good else "FAIL", what, got, sent), flush=True)


me = {"Host": "localhost:%d" % port}
post("the page itself", dict(me, Origin="http://localhost:%d" % port), 200)
post("a script without an origin", me, 200)
post("another web page", dict(me, Origin="https://example.com", **{"Content-Type": "text/plain"}), 403)
post("another program's page on this PC", dict(me, Origin="http://localhost:1"), 403)
post("a page without an address", dict(me, Origin="null"), 403)
post("another host name", {"Host": "example.com"}, 403)
srv.shutdown()
print("MONITOR TEST %s" % ("FAIL" if bad else "PASS"))
sys.exit(1 if bad else 0)

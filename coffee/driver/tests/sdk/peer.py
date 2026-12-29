"""Check the module loaded by the JS client from a separate Python connection."""
from pathlib import Path
import sys

bindings, port, module = sys.argv[1:]
sys.path.insert(0, bindings)
import cfjit_client

assert Path(cfjit_client.__file__).resolve() == Path(bindings) / "cfjit_client.py"
with cfjit_client.CfjitClient(tcp=("127.0.0.1", int(port))) as peer:
    assert peer.list_modules() == [int(module)]
    assert peer.call_i64("price", 4, 250) == 1000

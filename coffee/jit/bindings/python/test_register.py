"""Integration test for Python Context.register() bidirectional host callbacks."""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cfjit


def main():
    fixture = os.environ["CFJIT_FIRST_CFLIB"]
    with open(fixture, "rb") as f:
        data = f.read()

    # Input validation
    with cfjit.Context() as ctx:
        try:
            ctx.register("bad", 123, arity=1)
            raise AssertionError("expected TypeError for non-callable")
        except TypeError:
            pass
        for bad_arity in (-1, 9):
            try:
                ctx.register("bad", lambda *a: 0, arity=bad_arity)
                raise AssertionError(f"expected ValueError for arity={bad_arity}")
            except ValueError:
                pass

    # Live host callback round-trip
    seen = []

    def host_scale(x):
        seen.append(x)
        return 3 * x

    with cfjit.Context() as ctx:
        ctx.register("host_scale", host_scale, arity=1)
        assert len(ctx._callbacks) == 1
        mod = ctx.load(data)
        assert ctx.call_i64("compute", 7) == 22
        assert seen == [7]
        assert ctx.call_i64("compute", -1000000000000) == -3000000000000 + 1
        assert seen == [7, -1000000000000]
        ctx.unload(mod)
    assert len(ctx._callbacks) == 0
    print("Python register integration test PASSED")


if __name__ == "__main__":
    main()

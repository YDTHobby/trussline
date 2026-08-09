"""Frame-timeline analysis anchored on SurfaceFlinger's PID for a trace whose
ring buffer wrapped and lost the initial process-name scan."""
import sys

from perfetto.trace_processor import TraceProcessor

trace_path = sys.argv[1]
sf_pid = int(sys.argv[2])

tp = TraceProcessor(trace=trace_path)

print("== trace bounds ==")
for r in tp.query(
        "SELECT (end_ts - start_ts) / 1e9 AS span_s FROM trace_bounds"):
    print(f"retained span: {r.span_s:.3f} s")

print("== layer inventory by pid ==")
for r in tp.query("""
        SELECT p.pid, COALESCE(a.layer_name, '<null>') AS layer,
               COUNT(*) AS frames
        FROM actual_frame_timeline_slice a
        JOIN process p USING (upid)
        GROUP BY p.pid, a.layer_name
        ORDER BY frames DESC"""):
    print(f"pid={r.pid} layer={r.layer} frames={r.frames}")

base = f"""
    FROM actual_frame_timeline_slice a
    JOIN process p USING (upid)
    WHERE p.pid = {sf_pid} AND a.layer_name IS NULL
"""

print("== sf-pid app frames ==")
for r in tp.query(f"SELECT COUNT(*) AS n {base}"):
    print(f"frames: {r.n}")

for r in tp.query(f"""
        WITH f AS (SELECT a.ts {base})
        SELECT COUNT(*) AS n,
               ROUND(AVG(iv), 3) AS mean_ms,
               ROUND(1000.0 / AVG(iv), 3) AS fps,
               ROUND(MAX(iv), 3) AS max_ms
        FROM (SELECT (ts - LAG(ts) OVER (ORDER BY ts)) / 1e6 AS iv FROM f)
        WHERE iv IS NOT NULL"""):
    print(f"intervals: {r.n}  mean {r.mean_ms} ms  effective {r.fps} fps  "
          f"max gap {r.max_ms} ms")

print("== jank types ==")
for r in tp.query(f"""
        SELECT a.jank_type, COUNT(*) AS n {base}
        GROUP BY a.jank_type ORDER BY n DESC"""):
    print(f"{r.jank_type}: {r.n}")

tp.close()

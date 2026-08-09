-- Trussline bounded-performance summary for Perfetto trace_processor_shell.
--
-- Run from the repository root with the official Perfetto wrapper:
--   python <path-to-trace_processor.py> query -f android/tests/performance-summary.sql <trace>
--
-- SurfaceFlinger labels vary by device and a wrapped ring buffer can discard
-- process names. The surface_layer_inventory rows are intentionally emitted
-- first. The selected frame owner prefers a named SurfaceFlinger process, then
-- falls back to the UPID with the largest NULL-layer timeline. Verify its PID
-- against capture metadata before accepting the fallback on another device.

WITH
trussline_markers AS (
    SELECT
        name,
        COUNT(*) AS samples,
        ROUND(PERCENTILE(dur / 1000000.0, 50), 3) AS p50_ms,
        ROUND(PERCENTILE(dur / 1000000.0, 95), 3) AS p95_ms,
        ROUND(PERCENTILE(dur / 1000000.0, 99), 3) AS p99_ms,
        ROUND(MAX(dur) / 1000000.0, 3) AS max_ms
    FROM slice
    WHERE name GLOB 'Trussline.*'
    GROUP BY name
),
physics_residency AS (
    SELECT
        s.cpu,
        ROUND(SUM(s.dur) / 1000000.0, 3) AS runtime_ms
    FROM sched s
    JOIN thread t USING (utid)
    WHERE t.name = 'TrussPhysics'
      AND s.dur > 0
    GROUP BY s.cpu
),
surface_layer_inventory AS (
    SELECT
        p.pid AS process_pid,
        p.name AS process_name,
        COALESCE(a.layer_name, '<null>') AS layer_name,
        COUNT(*) AS frames
    FROM actual_frame_timeline_slice a
    JOIN process p USING (upid)
    GROUP BY p.pid, p.name, a.layer_name
),
surface_frame_owner AS (
    SELECT
        a.upid
    FROM actual_frame_timeline_slice a
    JOIN process p USING (upid)
    WHERE a.layer_name IS NULL
    GROUP BY a.upid
    ORDER BY
        MAX(CASE WHEN p.name GLOB '*surfaceflinger' THEN 1 ELSE 0 END) DESC,
        COUNT(*) DESC
    LIMIT 1
),
redmi_app_frames AS (
    SELECT
        a.ts,
        a.jank_type
    FROM actual_frame_timeline_slice a
    WHERE a.upid = (SELECT upid FROM surface_frame_owner)
      AND a.layer_name IS NULL
),
redmi_frame_intervals AS (
    SELECT
        (ts - LAG(ts) OVER (ORDER BY ts)) / 1000000.0 AS interval_ms
    FROM redmi_app_frames
),
redmi_jank_counts AS (
    SELECT
        jank_type,
        COUNT(*) AS frames
    FROM redmi_app_frames
    GROUP BY jank_type
)
SELECT
    'surface_layer_inventory' AS section,
    COALESCE(process_name, '<name lost>') || ' pid=' || process_pid || ' | ' || layer_name AS name,
    frames AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    NULL AS value,
    NULL AS unit
FROM surface_layer_inventory

UNION ALL

SELECT
    'atrace_marker' AS section,
    name,
    samples,
    p50_ms,
    p95_ms,
    p99_ms,
    max_ms,
    NULL AS value,
    NULL AS unit
FROM trussline_markers

UNION ALL

SELECT
    'physics_cpu_residency' AS section,
    'CPU' || cpu AS name,
    NULL AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    runtime_ms AS value,
    'ms' AS unit
FROM physics_residency

UNION ALL

SELECT
    'surface_frame_timeline' AS section,
    'frames' AS name,
    COUNT(*) AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    NULL AS value,
    NULL AS unit
FROM redmi_app_frames

UNION ALL

SELECT
    'surface_frame_timeline' AS section,
    'mean interval' AS name,
    COUNT(interval_ms) AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    ROUND(AVG(interval_ms), 3) AS value,
    'ms' AS unit
FROM redmi_frame_intervals

UNION ALL

SELECT
    'surface_frame_timeline' AS section,
    'effective rate' AS name,
    COUNT(interval_ms) AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    ROUND(1000.0 / AVG(interval_ms), 3) AS value,
    'fps' AS unit
FROM redmi_frame_intervals

UNION ALL

SELECT
    'surface_jank_type' AS section,
    jank_type AS name,
    frames AS samples,
    NULL AS p50_ms,
    NULL AS p95_ms,
    NULL AS p99_ms,
    NULL AS max_ms,
    NULL AS value,
    NULL AS unit
FROM redmi_jank_counts

ORDER BY section, name;

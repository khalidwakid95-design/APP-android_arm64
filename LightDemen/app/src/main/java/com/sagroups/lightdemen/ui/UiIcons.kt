package com.sagroups.lightdemen.ui

import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Fill
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import kotlin.math.cos
import kotlin.math.sin

/** Icons drawn on Canvas so the editor UI needs no vector assets or icon fonts. */
enum class UiIcon {
    Back, Gear, Undo, Redo,
    Cursor, Move, Rotate, Scale, Camera,
    Close, Play, Pause, StepFwd, StepBack, Loop, PlusCircle, Diamond,
    Hierarchy, Cube, Wrench, Animate
}

@Composable
fun UiIcon(
    icon: UiIcon,
    tint: Color,
    modifier: Modifier = Modifier,
    stroke: Dp = 1.8.dp,
    filled: Boolean = false
) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val sw = stroke.toPx()
        val st = Stroke(width = sw, cap = StrokeCap.Round, join = StrokeJoin.Round)

        fun o(x: Float, y: Float) = Offset(x * w, y * h)

        fun ln(x1: Float, y1: Float, x2: Float, y2: Float) {
            drawLine(tint, o(x1, y1), o(x2, y2), strokeWidth = sw, cap = StrokeCap.Round)
        }

        fun lnWide(x1: Float, y1: Float, x2: Float, y2: Float, widthScale: Float) {
            drawLine(tint, o(x1, y1), o(x2, y2), strokeWidth = sw * widthScale, cap = StrokeCap.Round)
        }

        fun poly(vararg pts: Float, close: Boolean = false, fill: Boolean = false) {
            val path = Path()
            path.moveTo(pts[0] * w, pts[1] * h)
            var i = 2
            while (i + 1 < pts.size) {
                path.lineTo(pts[i] * w, pts[i + 1] * h)
                i += 2
            }
            if (close) path.close()
            if (fill) drawPath(path, tint) else drawPath(path, tint, style = st)
        }

        fun circle(cx: Float, cy: Float, r: Float, fill: Boolean = false) {
            drawCircle(
                color = tint,
                radius = r * w,
                center = o(cx, cy),
                style = if (fill) Fill else st
            )
        }

        fun rrect(l: Float, t: Float, r: Float, b: Float, rad: Float, fill: Boolean = false) {
            val rr = RoundRect(Rect(o(l, t), o(r, b)), CornerRadius(rad * w, rad * h))
            val path = Path().apply { addRoundRect(rr) }
            if (fill) drawPath(path, tint) else drawPath(path, tint, style = st)
        }

        fun arc(l: Float, t: Float, r: Float, b: Float, start: Float, sweep: Float) {
            drawArc(
                color = tint,
                startAngle = start,
                sweepAngle = sweep,
                useCenter = false,
                topLeft = o(l, t),
                size = Size((r - l) * w, (b - t) * h),
                style = st
            )
        }

        when (icon) {
            UiIcon.Back -> poly(0.64f, 0.18f, 0.32f, 0.50f, 0.64f, 0.82f)

            UiIcon.Gear -> {
                circle(0.5f, 0.5f, 0.15f)
                for (k in 0 until 8) {
                    val a = Math.toRadians((k * 45).toDouble())
                    val c = cos(a).toFloat()
                    val s = sin(a).toFloat()
                    ln(0.5f + c * 0.25f, 0.5f + s * 0.25f, 0.5f + c * 0.38f, 0.5f + s * 0.38f)
                }
            }

            UiIcon.Undo -> {
                val path = Path().apply {
                    moveTo(0.17f * w, 0.40f * h)
                    lineTo(0.50f * w, 0.40f * h)
                    cubicTo(0.80f * w, 0.40f * h, 0.80f * w, 0.76f * h, 0.48f * w, 0.76f * h)
                    lineTo(0.34f * w, 0.76f * h)
                }
                drawPath(path, tint, style = st)
                ln(0.34f, 0.22f, 0.16f, 0.40f)
                ln(0.16f, 0.40f, 0.34f, 0.58f)
            }

            UiIcon.Redo -> {
                val path = Path().apply {
                    moveTo(0.83f * w, 0.40f * h)
                    lineTo(0.50f * w, 0.40f * h)
                    cubicTo(0.20f * w, 0.40f * h, 0.20f * w, 0.76f * h, 0.52f * w, 0.76f * h)
                    lineTo(0.66f * w, 0.76f * h)
                }
                drawPath(path, tint, style = st)
                ln(0.66f, 0.22f, 0.84f, 0.40f)
                ln(0.84f, 0.40f, 0.66f, 0.58f)
            }

            UiIcon.Cursor -> poly(
                0.22f, 0.10f,
                0.76f, 0.56f,
                0.49f, 0.58f,
                0.65f, 0.84f,
                0.55f, 0.89f,
                0.40f, 0.63f,
                0.22f, 0.75f,
                close = true,
                fill = true
            )

            UiIcon.Move -> {
                ln(0.5f, 0.2f, 0.5f, 0.8f)
                ln(0.2f, 0.5f, 0.8f, 0.5f)
                poly(0.38f, 0.28f, 0.5f, 0.15f, 0.62f, 0.28f)
                poly(0.38f, 0.72f, 0.5f, 0.85f, 0.62f, 0.72f)
                poly(0.28f, 0.38f, 0.15f, 0.5f, 0.28f, 0.62f)
                poly(0.72f, 0.38f, 0.85f, 0.5f, 0.72f, 0.62f)
            }

            UiIcon.Rotate -> {
                arc(0.18f, 0.18f, 0.82f, 0.82f, -60f, 300f)
                ln(0.335f, 0.225f, 0.33f, 0.42f)
                ln(0.335f, 0.225f, 0.52f, 0.235f)
            }

            UiIcon.Scale -> {
                rrect(0.16f, 0.16f, 0.64f, 0.64f, 0.08f)
                ln(0.48f, 0.48f, 0.84f, 0.16f)
                ln(0.84f, 0.16f, 0.62f, 0.16f)
                ln(0.84f, 0.16f, 0.84f, 0.38f)
            }

            UiIcon.Camera -> {
                rrect(0.10f, 0.30f, 0.62f, 0.72f, 0.08f)
                poly(0.66f, 0.50f, 0.88f, 0.34f, 0.88f, 0.66f, close = true, fill = filled)
            }

            UiIcon.Close -> {
                ln(0.24f, 0.24f, 0.76f, 0.76f)
                ln(0.76f, 0.24f, 0.24f, 0.76f)
            }

            UiIcon.Play -> poly(0.28f, 0.16f, 0.82f, 0.50f, 0.28f, 0.84f, close = true, fill = true)

            UiIcon.Pause -> {
                lnWide(0.36f, 0.24f, 0.36f, 0.76f, 2.4f)
                lnWide(0.64f, 0.24f, 0.64f, 0.76f, 2.4f)
            }

            UiIcon.StepBack -> {
                lnWide(0.26f, 0.24f, 0.26f, 0.76f, 2.2f)
                poly(0.76f, 0.20f, 0.76f, 0.80f, 0.40f, 0.50f, close = true, fill = true)
            }

            UiIcon.StepFwd -> {
                lnWide(0.74f, 0.24f, 0.74f, 0.76f, 2.2f)
                poly(0.24f, 0.20f, 0.24f, 0.80f, 0.60f, 0.50f, close = true, fill = true)
            }

            UiIcon.Loop -> {
                arc(0.20f, 0.20f, 0.80f, 0.80f, 200f, 140f)
                arc(0.20f, 0.20f, 0.80f, 0.80f, 20f, 140f)
                ln(0.782f, 0.397f, 0.635f, 0.445f)
                ln(0.782f, 0.397f, 0.78f, 0.235f)
                ln(0.218f, 0.603f, 0.365f, 0.555f)
                ln(0.218f, 0.603f, 0.22f, 0.765f)
            }

            UiIcon.PlusCircle -> {
                circle(0.5f, 0.5f, 0.34f)
                ln(0.5f, 0.32f, 0.5f, 0.68f)
                ln(0.32f, 0.5f, 0.68f, 0.5f)
            }

            UiIcon.Diamond -> poly(
                0.50f, 0.14f,
                0.82f, 0.50f,
                0.50f, 0.86f,
                0.18f, 0.50f,
                close = true,
                fill = true
            )

            UiIcon.Hierarchy -> {
                rrect(0.34f, 0.10f, 0.66f, 0.32f, 0.05f)
                ln(0.5f, 0.32f, 0.5f, 0.50f)
                ln(0.22f, 0.50f, 0.78f, 0.50f)
                ln(0.22f, 0.50f, 0.22f, 0.64f)
                ln(0.78f, 0.50f, 0.78f, 0.64f)
                rrect(0.10f, 0.64f, 0.34f, 0.86f, 0.05f)
                rrect(0.66f, 0.64f, 0.90f, 0.86f, 0.05f)
            }

            UiIcon.Cube -> {
                poly(
                    0.50f, 0.09f,
                    0.86f, 0.30f,
                    0.86f, 0.70f,
                    0.50f, 0.91f,
                    0.14f, 0.70f,
                    0.14f, 0.30f,
                    close = true
                )
                poly(0.14f, 0.30f, 0.50f, 0.51f, 0.86f, 0.30f)
                ln(0.50f, 0.51f, 0.50f, 0.91f)
            }

            UiIcon.Wrench -> {
                arc(0.44f, 0.10f, 0.88f, 0.54f, -35f, 275f)
                ln(0.565f, 0.445f, 0.20f, 0.80f)
                ln(0.20f, 0.80f, 0.28f, 0.80f)
                ln(0.20f, 0.80f, 0.20f, 0.72f)
            }

            UiIcon.Animate -> {
                lnWide(0.16f, 0.26f, 0.16f, 0.74f, 1.7f)
                poly(0.32f, 0.18f, 0.85f, 0.50f, 0.32f, 0.82f, close = true, fill = true)
            }
        }
    }
}

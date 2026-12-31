package com.sagroups.lightdemen.ui

import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import kotlin.math.cos
import kotlin.math.sin

/** Lightweight hand-drawn icons so the app needs no icon font or vector assets. */
enum class LdIcon { Gem, Import, Camera, Reset, Spin, Wire, Grid, Check }

@Composable
fun LdIcon(
    icon: LdIcon,
    tint: Color,
    modifier: Modifier = Modifier,
    stroke: Dp = 1.9.dp,
    filled: Boolean = false
) {
    Canvas(modifier = modifier) {
        val w = size.width
        val h = size.height
        val st = Stroke(
            width = stroke.toPx(),
            cap = StrokeCap.Round,
            join = StrokeJoin.Round
        )

        fun off(x: Float, y: Float) = Offset(x * w, y * h)

        fun seg(x1: Float, y1: Float, x2: Float, y2: Float) {
            drawLine(tint, off(x1, y1), off(x2, y2), strokeWidth = st.width, cap = StrokeCap.Round)
        }

        fun poly(points: List<Pair<Float, Float>>, close: Boolean = false, fill: Boolean = false) {
            val path = Path()
            points.forEachIndexed { i, (x, y) ->
                if (i == 0) path.moveTo(x * w, y * h) else path.lineTo(x * w, y * h)
            }
            if (close) path.close()
            if (fill) drawPath(path, color = tint) else drawPath(path, color = tint, style = st)
        }

        when (icon) {
            LdIcon.Gem -> {
                val body = listOf(
                    0.50f to 0.08f, 0.86f to 0.35f, 0.72f to 0.84f,
                    0.28f to 0.84f, 0.14f to 0.35f
                )
                poly(body, close = true, fill = filled)
                if (!filled) {
                    seg(0.14f, 0.35f, 0.86f, 0.35f)
                    poly(listOf(0.50f to 0.08f, 0.36f to 0.35f, 0.50f to 0.84f, 0.64f to 0.35f), close = true)
                }
            }

            LdIcon.Import -> {
                seg(0.50f, 0.10f, 0.50f, 0.62f)
                poly(listOf(0.29f to 0.42f, 0.50f to 0.64f, 0.71f to 0.42f))
                poly(listOf(0.14f to 0.74f, 0.14f to 0.90f, 0.86f to 0.90f, 0.86f to 0.74f))
            }

            LdIcon.Camera -> {
                drawRoundRect(
                    color = tint,
                    topLeft = off(0.08f, 0.28f),
                    size = Size(0.84f * w, 0.60f * h),
                    cornerRadius = CornerRadius(0.10f * w, 0.10f * h),
                    style = st
                )
                poly(listOf(0.33f to 0.28f, 0.40f to 0.15f, 0.60f to 0.15f, 0.67f to 0.28f))
                drawCircle(
                    color = tint,
                    radius = 0.17f * w,
                    center = off(0.50f, 0.59f),
                    style = st
                )
                if (filled) drawCircle(color = tint, radius = 0.075f * w, center = off(0.50f, 0.59f))
            }

            LdIcon.Reset -> {
                drawArc(
                    color = tint,
                    startAngle = -55f,
                    sweepAngle = 292f,
                    useCenter = false,
                    topLeft = off(0.20f, 0.22f),
                    size = Size(0.60f * w, 0.60f * h),
                    style = st
                )
                val ang = Math.toRadians(237.0)
                val ex = 0.50f + 0.30f * cos(ang).toFloat()
                val ey = 0.52f + 0.30f * sin(ang).toFloat()
                // Arrow head pointing clockwise along the arc.
                seg(ex, ey, ex - 0.03f, ey + 0.20f)
                seg(ex, ey, ex + 0.18f, ey + 0.05f)
            }

            LdIcon.Spin -> {
                fun arcWithHead(start: Float, sweep: Float) {
                    drawArc(
                        color = tint,
                        startAngle = start,
                        sweepAngle = sweep,
                        useCenter = false,
                        topLeft = off(0.18f, 0.18f),
                        size = Size(0.64f * w, 0.64f * h),
                        style = st
                    )
                    val end = Math.toRadians((start + sweep).toDouble())
                    val ex = 0.50f + 0.32f * cos(end).toFloat()
                    val ey = 0.50f + 0.32f * sin(end).toFloat()
                    val dir = if (sweep > 0) 1.0f else -1.0f
                    val tx = -sin(end).toFloat() * dir
                    val ty = cos(end).toFloat() * dir
                    val back = 0.20f
                    val wing = 0.13f
                    seg(
                        ex, ey,
                        ex - tx * back + ty * wing,
                        ey - ty * back - tx * wing
                    )
                    seg(
                        ex, ey,
                        ex - tx * back - ty * wing,
                        ey - ty * back + tx * wing
                    )
                }
                arcWithHead(-50f, 200f)
                arcWithHead(130f, 200f)
            }

            LdIcon.Wire -> {
                poly(
                    listOf(
                        0.14f to 0.36f, 0.64f to 0.36f, 0.64f to 0.86f,
                        0.14f to 0.86f
                    ),
                    close = true
                )
                poly(
                    listOf(
                        0.36f to 0.14f, 0.86f to 0.14f, 0.86f to 0.64f,
                        0.36f to 0.64f
                    ),
                    close = true
                )
                seg(0.14f, 0.36f, 0.36f, 0.14f)
                seg(0.64f, 0.36f, 0.86f, 0.14f)
                seg(0.64f, 0.86f, 0.86f, 0.64f)
            }

            LdIcon.Grid -> {
                drawRoundRect(
                    color = tint,
                    topLeft = off(0.12f, 0.12f),
                    size = Size(0.76f * w, 0.76f * h),
                    cornerRadius = CornerRadius(0.12f * w, 0.12f * h),
                    style = st
                )
                seg(0.50f, 0.12f, 0.50f, 0.88f)
                seg(0.12f, 0.50f, 0.88f, 0.50f)
            }

            LdIcon.Check -> {
                poly(listOf(0.20f to 0.54f, 0.42f to 0.76f, 0.82f to 0.26f))
            }
        }
    }
}

/** Helper used by screenshot / empty-state artwork. */
fun DrawScope.drawSoftCircle(color: Color, rect: Rect, alpha: Float) {
    drawOval(color = color.copy(alpha = alpha), topLeft = rect.topLeft, size = rect.size)
}

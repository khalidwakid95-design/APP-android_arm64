package com.sagroups.lightdemen.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.sagroups.lightdemen.NativeBridge
import com.sagroups.lightdemen.NativeResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlin.math.abs
import kotlin.math.sin

// ---------------------------------------------------------------------------
// Palette (mirrors the reference studio mockup)
// ---------------------------------------------------------------------------

private val UiBg = Color(0xFF0B0E13)
private val UiTopBg = Color(0xFF0D1015)
private val UiPanelBg = Color(0xFF11141A)
private val UiLine = Color(0xFF1F242D)
private val UiLineStrong = Color(0xFF2B313C)
private val UiText = Color(0xFFF3F5F9)
private val UiTextSecondary = Color(0xFFAAB2C0)
private val UiTextMuted = Color(0xFF7A8393)
private val UiIconIdle = Color(0xFFD2D8E2)
private val UiCyan = Color(0xFF41D6F0)
private val UiRed = Color(0xFFEC4A52)
private val UiSegBg = Color(0xFF161A21)
private val UiSegSelected = Color(0xFF2C323D)

// ---------------------------------------------------------------------------
// Entry point: boots the native Vulkan engine, then shows the studio screen.
// ---------------------------------------------------------------------------

@Composable
fun LightDemenApp() {
    var phase by remember { mutableStateOf(0) } // 0 = booting, 1 = ready, 2 = failed
    var bootError by remember { mutableStateOf<String?>(null) }
    var bootAttempt by remember { mutableIntStateOf(0) }

    LaunchedEffect(bootAttempt) {
        phase = 0
        bootError = null
        val result = withContext(Dispatchers.IO) {
            try {
                if (bootAttempt > 0) {
                    runCatching { NativeBridge.nativeDestroy() }
                }
                NativeBridge.create()
            } catch (t: Throwable) {
                NativeResult.Error(t.message ?: t.javaClass.simpleName)
            }
        }
        when (result) {
            is NativeResult.Ok -> phase = 1
            is NativeResult.Error -> {
                bootError = result.message
                phase = 2
            }
        }
    }

    if (phase == 1) {
        LightDemenTheme {
            ViewerScreen()
        }
    } else {
        LightDemenTheme {
            BootScreen(
                failedMessage = if (phase == 2) bootError else null,
                onRetry = { bootAttempt += 1 }
            )
        }
    }
}

// ---------------------------------------------------------------------------
// Studio screen
// ---------------------------------------------------------------------------

@Composable
fun ViewerScreen() {
    var busy by remember { mutableStateOf(true) }
    var tab by remember { mutableIntStateOf(0) }          // Solid, Wire, Material, Render
    var tool by remember { mutableIntStateOf(0) }         // left rail selection
    var navSelected by remember { mutableIntStateOf(3) }  // Animate active
    var timelineOpen by remember { mutableStateOf(true) }
    var playing by remember { mutableStateOf(true) }      // auto-rotate

    // ---- Load the built-in default cube.
    LaunchedEffect(Unit) {
        withContext(Dispatchers.IO) { NativeBridge.loadDemo() }
        busy = false
    }

    // ---- Pause rendering while the app is in the background.
    val lifecycleOwner = LocalLifecycleOwner.current
    DisposableEffect(lifecycleOwner) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_RESUME -> runCatching { NativeBridge.nativeSetActive(true) }
                Lifecycle.Event.ON_PAUSE -> runCatching { NativeBridge.nativeSetActive(false) }
                else -> Unit
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }

    fun selectTab(next: Int) {
        tab = next
        when (next) {
            0 -> { // Solid
                NativeBridge.nativeSetWireframe(false)
                NativeBridge.nativeSetMode(0)
            }
            1 -> { // Wire
                NativeBridge.nativeSetMode(0)
                NativeBridge.nativeSetWireframe(true)
            }
            2 -> { // Material
                NativeBridge.nativeSetWireframe(false)
                NativeBridge.nativeSetMode(1)
            }
            else -> { // Render
                NativeBridge.nativeSetWireframe(false)
                NativeBridge.nativeSetMode(2)
            }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(UiBg)
            .statusBarsPadding()
    ) {
        StudioHeader(onBack = { NativeBridge.nativeResetCamera() })

        StudioTabs(tab = tab, onSelect = { selectTab(it) })
        Spacer(Modifier.height(4.dp))

        Box(
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f)
        ) {
            ViewportContent(
                busy = busy,
                tool = tool,
                onTool = { tool = it }
            )
        }

        TimelinePanel(
            open = timelineOpen,
            playing = playing,
            onTogglePlay = {
                playing = !playing
                NativeBridge.nativeSetAutoRotate(playing)
            },
            onClose = { timelineOpen = false }
        )

        BottomNav(
            selected = navSelected,
            onSelect = { index ->
                navSelected = index
                if (index == 3) timelineOpen = true
            }
        )
    }
}

// ---------------------------------------------------------------------------
// Top bar: back, project title, Export, settings
// ---------------------------------------------------------------------------

@Composable
private fun StudioHeader(onBack: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(50.dp)
            .padding(start = 6.dp, end = 12.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(34.dp)
                .clip(CircleShape)
                .clickable(onClick = onBack),
            contentAlignment = Alignment.Center
        ) {
            UiIcon(UiIcon.Back, UiText, Modifier.size(20.dp), stroke = 2.1.dp)
        }
        Spacer(Modifier.width(2.dp))
        Text(
            text = "Project: Character_Walk_01",
            color = UiText,
            fontSize = 15.5.sp,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f)
        )
        Spacer(Modifier.width(8.dp))
        val exportShape = RoundedCornerShape(11.dp)
        Box(
            modifier = Modifier
                .height(32.dp)
                .clip(exportShape)
                .background(Color(0xFF1F242D))
                .border(1.dp, UiLineStrong, exportShape)
                .clickable { }
                .padding(horizontal = 13.dp),
            contentAlignment = Alignment.Center
        ) {
            Text(
                "Export",
                color = UiText,
                fontSize = 13.sp,
                fontWeight = FontWeight.Medium
            )
        }
        Spacer(Modifier.width(8.dp))
        Box(
            modifier = Modifier
                .size(32.dp)
                .clip(CircleShape)
                .clickable { },
            contentAlignment = Alignment.Center
        ) {
            UiIcon(UiIcon.Gear, UiText, Modifier.size(21.dp), stroke = 1.7.dp)
        }
    }
}

// ---------------------------------------------------------------------------
// Second row: undo / redo + segmented shading tabs
// ---------------------------------------------------------------------------

@Composable
private fun StudioTabs(tab: Int, onSelect: (Int) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(42.dp)
            .padding(start = 12.dp, end = 14.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(28.dp)
                .clip(CircleShape)
                .clickable { NativeBridge.nativeResetCamera() },
            contentAlignment = Alignment.Center
        ) {
            UiIcon(UiIcon.Undo, UiTextSecondary, Modifier.size(19.dp))
        }
        Spacer(Modifier.width(4.dp))
        Box(
            modifier = Modifier
                .size(28.dp)
                .clip(CircleShape)
                .clickable { },
            contentAlignment = Alignment.Center
        ) {
            UiIcon(UiIcon.Redo, UiTextSecondary.copy(alpha = 0.5f), Modifier.size(19.dp))
        }
        Spacer(Modifier.width(8.dp))

        val labels = listOf("Solid", "Wire", "Material", "Render")
        val segShape = RoundedCornerShape(12.dp)
        Row(
            modifier = Modifier
                .weight(1f)
                .height(36.dp)
                .clip(segShape)
                .background(UiSegBg)
                .border(1.dp, UiLine, segShape)
                .padding(3.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            labels.forEachIndexed { index, label ->
                val selected = tab == index
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .clip(RoundedCornerShape(9.dp))
                        .background(if (selected) UiSegSelected else Color.Transparent)
                        .clickable { onSelect(index) },
                    contentAlignment = Alignment.Center
                ) {
                    Text(
                        label,
                        color = if (selected) UiText else UiTextSecondary,
                        fontSize = 12.5.sp,
                        fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                        maxLines = 1
                    )
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Viewport with Vulkan surface, gestures and floating overlays
// ---------------------------------------------------------------------------

@Composable
private fun ViewportContent(
    busy: Boolean,
    tool: Int,
    onTool: (Int) -> Unit
) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF0E1117))
    ) {
        // 1. Vulkan surface.
        AndroidView(
            factory = { ctx -> VulkanSurfaceView(ctx) },
            modifier = Modifier.fillMaxSize()
        )

        // 2. Touch layer: drag = orbit, pinch = zoom, two-finger drag = pan.
        Box(
            modifier = Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    awaitEachGesture {
                        awaitFirstDown(requireUnconsumed = false)
                        var active = true
                        while (active) {
                            val event = awaitPointerEvent()
                            active = event.changes.any { it.pressed }
                            if (event.changes.any { it.isConsumed }) continue
                            val pressed = event.changes.filter { it.pressed }
                            if (pressed.size >= 2) {
                                val a = pressed[0]
                                val b = pressed[1]
                                val prevA = a.previousPosition
                                val prevB = b.previousPosition
                                val prevDist = (prevA - prevB).getDistance()
                                val currDist = (a.position - b.position).getDistance()
                                if (prevDist > 0.5f && currDist > 0.5f) {
                                    val scale = currDist / prevDist
                                    if (scale.isFinite() && scale > 0.01f) {
                                        NativeBridge.nativeZoom(scale)
                                    }
                                }
                                val prevMid = (prevA + prevB) * 0.5f
                                val currMid = (a.position + b.position) * 0.5f
                                val delta = currMid - prevMid
                                if (delta != Offset.Zero) {
                                    NativeBridge.nativePan(
                                        delta.x / size.width.coerceAtLeast(1).toFloat(),
                                        delta.y / size.height.coerceAtLeast(1).toFloat()
                                    )
                                }
                            } else if (pressed.size == 1) {
                                val change = pressed[0]
                                val delta = change.position - change.previousPosition
                                if (delta != Offset.Zero) {
                                    NativeBridge.nativeOrbit(delta.x, delta.y)
                                }
                            }
                        }
                    }
                }
        )

        // 3. Orientation gizmo, top-right.
        AxisGizmo(
            modifier = Modifier
                .align(Alignment.TopEnd)
                .padding(top = 12.dp, end = 16.dp)
                .size(66.dp)
        )

        // 4. Left tool rail.
        ToolRail(
            selected = tool,
            onSelect = onTool,
            modifier = Modifier
                .align(Alignment.CenterStart)
                .padding(start = 10.dp)
        )

        // 5. Camera label, bottom-left.
        Row(
            modifier = Modifier
                .align(Alignment.BottomStart)
                .padding(start = 12.dp, bottom = 10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            MiniAxis(Modifier.size(20.dp))
            Spacer(Modifier.width(6.dp))
            Text(
                "Cam: Perspective",
                color = Color(0xFFD9DFE8),
                fontSize = 11.5.sp,
                fontWeight = FontWeight.Medium,
                maxLines = 1
            )
        }

        // 6. Selection badge, bottom-right.
        val badgeShape = RoundedCornerShape(10.dp)
        Row(
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(end = 12.dp, bottom = 10.dp)
                .clip(badgeShape)
                .background(Color(0xD90D1016))
                .border(1.dp, UiLineStrong, badgeShape)
                .padding(horizontal = 9.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            UiIcon(UiIcon.Cube, Color(0xFFD7DEE8), Modifier.size(14.dp), stroke = 1.6.dp)
            Spacer(Modifier.width(6.dp))
            Text(
                "Mesh: Robot_Body  |  Selected",
                color = Color(0xFFE8EDF4),
                fontSize = 11.sp,
                fontWeight = FontWeight.Medium,
                maxLines = 1
            )
        }

        // 7. Loading scrim.
        if (busy) {
            LoadingOverlay(label = "Loading…", accent = UiCyan)
        }
    }
}

@Composable
private fun AxisGizmo(modifier: Modifier = Modifier) {
    val measurer = rememberTextMeasurer()
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val cx = 0.50f * w
        val cy = 0.54f * h
        val sw = 1.7.dp.toPx()

        fun dot(px: Float, py: Float, color: Color, r: Float) {
            drawCircle(color, r, Offset(px, py))
        }

        fun axis(ex: Float, ey: Float, color: Color, label: String, lx: Float, ly: Float) {
            drawLine(color, Offset(cx, cy), Offset(ex * w, ey * h), sw, StrokeCap.Round)
            dot(ex * w, ey * h, color, 3.4.dp.toPx())
            val layout = measurer.measure(
                label,
                TextStyle(color = color, fontSize = 9.sp, fontWeight = FontWeight.Bold)
            )
            drawText(
                layout,
                topLeft = Offset(
                    lx * w - layout.size.width * 0.5f,
                    ly * h - layout.size.height * 0.5f
                )
            )
        }

        // Dim negative-axis hints.
        dot(0.20f * w, 0.42f * h, Color(0x99FF6B6B), 2.3.dp.toPx())
        dot(0.50f * w, 0.86f * h, Color(0x9985E07A), 2.3.dp.toPx())
        dot(0.80f * w, 0.44f * h, Color(0x994F9BFF), 2.3.dp.toPx())

        axis(0.50f, 0.16f, Color(0xFF7DDC6E), "Y", 0.50f, 0.06f)
        axis(0.83f, 0.63f, Color(0xFFFF6666), "X", 0.93f, 0.66f)
        axis(0.17f, 0.65f, Color(0xFF5B9BFF), "Z", 0.07f, 0.69f)
        drawCircle(Color(0xFFD7DEE8), 2.6.dp.toPx(), Offset(cx, cy))
    }
}

@Composable
private fun MiniAxis(modifier: Modifier = Modifier) {
    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val sw = 1.3.dp.toPx()
        val ox = 0.42f * w
        val oy = 0.60f * h
        drawLine(Color(0xFF7DDC6E), Offset(ox, oy), Offset(ox, 0.10f * h), sw, StrokeCap.Round)
        drawLine(Color(0xFFFF6666), Offset(ox, oy), Offset(0.92f * w, 0.82f * h), sw, StrokeCap.Round)
        drawLine(Color(0xFF5B9BFF), Offset(ox, oy), Offset(0.08f * w, 0.88f * h), sw, StrokeCap.Round)
    }
}

@Composable
private fun ToolRail(selected: Int, onSelect: (Int) -> Unit, modifier: Modifier = Modifier) {
    val icons = listOf(UiIcon.Cursor, UiIcon.Move, UiIcon.Rotate, UiIcon.Scale, UiIcon.Camera)
    val railShape = RoundedCornerShape(16.dp)
    Column(
        modifier = modifier
            .clip(railShape)
            .background(Color(0xE6141820))
            .border(1.dp, UiLineStrong, railShape)
            .padding(3.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        icons.forEachIndexed { index, icon ->
            val sel = selected == index
            val btnShape = RoundedCornerShape(11.dp)
            Box(
                modifier = Modifier
                    .size(36.dp)
                    .clip(btnShape)
                    .background(if (sel) Color(0xFF143844) else Color.Transparent)
                    .then(
                        if (sel) Modifier.border(1.dp, UiCyan.copy(alpha = 0.55f), btnShape)
                        else Modifier
                    )
                    .clickable {
                        if (index == 4) {
                            NativeBridge.nativeResetCamera()
                        } else {
                            onSelect(index)
                        }
                    },
                contentAlignment = Alignment.Center
            ) {
                UiIcon(
                    icon,
                    if (sel) UiCyan else UiIconIdle,
                    Modifier.size(19.dp),
                    stroke = 1.8.dp
                )
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Timeline panel
// ---------------------------------------------------------------------------

private data class TimelineTrack(
    val label: String,
    val start: Float,
    val end: Float,
    val keys: List<Float>,
    val seed: Int
)

private val timelineTracks = listOf(
    TimelineTrack("Hip", 3f, 48f, listOf(3f, 17f, 31f, 48f), 1),
    TimelineTrack("Left Leg", 12f, 36f, listOf(12f, 24f, 36f), 2),
    TimelineTrack("Right Leg", 19f, 62f, listOf(19f, 36f, 52f, 62f), 3)
)
private const val PLAYHEAD_FRAME = 32f
private const val RULER_MAX_FRAME = 60f

@Composable
private fun TimelinePanel(
    open: Boolean,
    playing: Boolean,
    onTogglePlay: () -> Unit,
    onClose: () -> Unit
) {
    val panelShape = RoundedCornerShape(topStart = 22.dp, topEnd = 22.dp)
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(panelShape)
            .background(UiPanelBg)
            .border(1.dp, UiLine, panelShape)
            .padding(top = 6.dp)
    ) {
        // Drag handle.
        Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            Box(
                Modifier
                    .width(34.dp)
                    .height(4.dp)
                    .clip(RoundedCornerShape(50))
                    .background(Color(0xFF3F4756))
            )
        }
        Spacer(Modifier.height(4.dp))

        // Title row.
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(28.dp)
                .padding(start = 16.dp, end = 10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                "Timeline - Frame 32 / 120",
                color = UiText,
                fontSize = 15.sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                modifier = Modifier.weight(1f)
            )
            Box(
                modifier = Modifier
                    .size(26.dp)
                    .clip(CircleShape)
                    .clickable(onClick = onClose),
                contentAlignment = Alignment.Center
            ) {
                UiIcon(UiIcon.Close, Color(0xFFD0D6E0), Modifier.size(15.dp), stroke = 2.dp)
            }
        }

        if (open) {
            TimelineCanvas(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(104.dp)
            )
            TransportRow(playing = playing, onTogglePlay = onTogglePlay)
            Spacer(Modifier.height(6.dp))
        } else {
            Spacer(Modifier.height(6.dp))
        }
    }
}

@Composable
private fun TimelineCanvas(modifier: Modifier = Modifier) {
    val measurer = rememberTextMeasurer()
    val labelStyle = TextStyle(color = Color(0xFFC9D0DC), fontSize = 11.5.sp, fontWeight = FontWeight.Medium)
    val rulerStyle = TextStyle(color = Color(0xFF8B94A4), fontSize = 9.5.sp)
    val frameStyle = TextStyle(color = Color.White, fontSize = 9.sp, fontWeight = FontWeight.Bold)

    Canvas(modifier) {
        val w = size.width
        val h = size.height
        val laneLeft = 56.dp.toPx()
        val laneRight = w - 2.dp.toPx()
        fun fx(frame: Float): Float = laneLeft + (frame / RULER_MAX_FRAME) * (laneRight - laneLeft)

        val rowTop0 = 26.dp.toPx()
        val rowH = 22.dp.toPx()
        val rowGap = 5.dp.toPx()
        val rulerBottom = 20.dp.toPx()

        // ---- Ruler ticks.
        for (f in 0..60 step 2) {
            val x = fx(f.toFloat())
            val major = f % 10 == 0
            val tickH = if (major) 6.dp.toPx() else 3.dp.toPx()
            drawLine(
                color = if (major) Color(0xFF4B5362) else Color(0xFF2C323D),
                start = Offset(x, rulerBottom - tickH),
                end = Offset(x, rulerBottom),
                strokeWidth = 1.dp.toPx()
            )
        }
        // Ruler numbers 0..60.
        for (f in 0..60 step 10) {
            val layout = measurer.measure(f.toString(), rulerStyle)
            val tx = (fx(f.toFloat()) - layout.size.width * 0.5f)
                .coerceIn(laneLeft - 2.dp.toPx(), w - layout.size.width - 1.dp.toPx())
            drawText(layout, topLeft = Offset(tx, 0f))
        }
        // Hairline under ruler.
        drawLine(
            Color(0xFF1E232C),
            Offset(0f, 21.5f.dp.toPx()),
            Offset(w, 21.5f.dp.toPx()),
            1.dp.toPx()
        )

        // ---- Tracks.
        timelineTracks.forEachIndexed { index, track ->
            val top = rowTop0 + index * (rowH + rowGap)
            val bottom = top + rowH
            val midY = (top + bottom) * 0.5f

            // Lane background.
            drawRoundRect(
                color = Color(0xFF0B0E13),
                topLeft = Offset(laneLeft, top),
                size = Size(w - laneLeft, rowH),
                cornerRadius = CornerRadius(6.dp.toPx(), 6.dp.toPx())
            )

            // Track name.
            val labelLayout = measurer.measure(track.label, labelStyle)
            drawText(
                labelLayout,
                topLeft = Offset(16.dp.toPx(), midY - labelLayout.size.height * 0.5f)
            )

            // Clip block.
            val inset = 3.dp.toPx()
            val x0 = fx(track.start)
            val x1 = fx(track.end)
            drawRoundRect(
                color = Color(0xFF1C4B57),
                topLeft = Offset(x0, top + inset),
                size = Size(x1 - x0, rowH - inset * 2f),
                cornerRadius = CornerRadius(4.dp.toPx(), 4.dp.toPx())
            )

            // Waveform bars inside the clip.
            val barStep = 3.dp.toPx()
            val barMaxHalf = (rowH - inset * 2f - 6.dp.toPx()) * 0.5f
            var bx = x0 + 6.dp.toPx()
            var k = 0
            while (bx < x1 - 5.dp.toPx()) {
                val a = abs(sin(k * 0.9f + track.seed * 1.7f))
                val b = abs(sin(k * 0.23f + track.seed * 0.8f))
                val amp = 0.22f + 0.78f * a * (0.5f + 0.5f * b)
                val half = (barMaxHalf * amp).coerceAtLeast(1.dp.toPx())
                drawLine(
                    color = Color(0xFF63CFE2).copy(alpha = 0.78f),
                    start = Offset(bx, midY - half),
                    end = Offset(bx, midY + half),
                    strokeWidth = 1.1.dp.toPx(),
                    cap = StrokeCap.Round
                )
                bx += barStep
                k++
            }

            // Keyframe diamonds.
            track.keys.forEach { keyFrame ->
                val kx = fx(keyFrame).coerceIn(x0 + 4.dp.toPx(), x1 - 4.dp.toPx())
                val r = 3.4.dp.toPx()
                val path = Path().apply {
                    moveTo(kx, midY - r)
                    lineTo(kx + r, midY)
                    lineTo(kx, midY + r)
                    lineTo(kx - r, midY)
                    close()
                }
                drawPath(path, Color(0xFFE6EDF5))
            }
        }

        // ---- Playhead.
        val px = fx(PLAYHEAD_FRAME)
        drawLine(
            color = Color(0xFFF0535A),
            start = Offset(px, 15.dp.toPx()),
            end = Offset(px, h),
            strokeWidth = 1.4.dp.toPx()
        )
        val tagHalf = 11.dp.toPx()
        val tagH = 15.dp.toPx()
        drawRoundRect(
            color = Color(0xFFE8484F),
            topLeft = Offset(px - tagHalf, 0f),
            size = Size(tagHalf * 2f, tagH),
            cornerRadius = CornerRadius(4.dp.toPx(), 4.dp.toPx())
        )
        val num = measurer.measure("32", frameStyle)
        drawText(
            num,
            topLeft = Offset(px - num.size.width * 0.5f, (tagH - num.size.height) * 0.5f)
        )
    }
}

@Composable
private fun TransportRow(playing: Boolean, onTogglePlay: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(42.dp)
            .padding(start = 12.dp, end = 14.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        TransportButton(
            icon = if (playing) UiIcon.Pause else UiIcon.Play,
            description = if (playing) "Pause rotation" else "Play rotation",
            onClick = onTogglePlay
        )
        Spacer(Modifier.width(6.dp))
        TransportButton(icon = UiIcon.StepFwd, description = "Next frame", onClick = {})
        Spacer(Modifier.width(6.dp))
        TransportButton(icon = UiIcon.StepBack, description = "Previous frame", onClick = {})
        Spacer(Modifier.width(6.dp))
        TransportButton(icon = UiIcon.Loop, description = "Loop", onClick = {})

        Spacer(Modifier.weight(1f))

        val keyShape = RoundedCornerShape(11.dp)
        Row(
            modifier = Modifier
                .height(32.dp)
                .clip(keyShape)
                .background(
                    Brush.horizontalGradient(listOf(Color(0xFF4FE0F7), Color(0xFF2CC0E2)))
                )
                .clickable { }
                .padding(horizontal = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            UiIcon(UiIcon.PlusCircle, Color(0xFF06141A), Modifier.size(16.dp), stroke = 2.1.dp)
            Spacer(Modifier.width(5.dp))
            UiIcon(UiIcon.Diamond, Color(0xFF06141A), Modifier.size(10.dp))
            Spacer(Modifier.width(5.dp))
            Text(
                "Keyframe",
                color = Color(0xFF06141A),
                fontSize = 13.sp,
                fontWeight = FontWeight.Bold,
                maxLines = 1
            )
        }
    }
}

@Composable
private fun TransportButton(icon: UiIcon, description: String, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .size(30.dp)
            .clip(CircleShape)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        UiIcon(icon, UiIconIdle, Modifier.size(19.dp), stroke = 1.8.dp)
    }
}

// ---------------------------------------------------------------------------
// Bottom navigation
// ---------------------------------------------------------------------------

@Composable
private fun BottomNav(selected: Int, onSelect: (Int) -> Unit) {
    val items = listOf(
        UiIcon.PlusCircle to "Add",
        UiIcon.Hierarchy to "Hierarchy",
        UiIcon.Cube to "Materials",
        UiIcon.Animate to "Animate",
        UiIcon.Wrench to "Tools"
    )
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .background(UiTopBg)
            .navigationBarsPadding()
    ) {
        Box(
            Modifier
                .fillMaxWidth()
                .height(1.dp)
                .background(UiLine)
        )
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(58.dp)
                .padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            items.forEachIndexed { index, (icon, label) ->
                val sel = selected == index
                val tint = if (sel) UiCyan else Color(0xFF8C95A5)
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .clickable { onSelect(index) },
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center
                ) {
                    UiIcon(icon, tint, Modifier.size(21.dp), stroke = 1.8.dp)
                    Spacer(Modifier.height(3.dp))
                    Text(
                        label,
                        color = tint,
                        fontSize = 10.sp,
                        fontWeight = if (sel) FontWeight.SemiBold else FontWeight.Normal,
                        maxLines = 1
                    )
                }
            }
        }
    }
}

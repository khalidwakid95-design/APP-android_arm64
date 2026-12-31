package com.sagroups.lightdemen.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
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

// ---------------------------------------------------------------------------
// Entry point: boots the native Vulkan engine, then shows the fullscreen view.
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
// Fullscreen viewport with the default cube
// ---------------------------------------------------------------------------

@Composable
fun ViewerScreen() {
    val context = LocalContext.current
    var busy by remember { mutableStateOf(true) }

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

    val pillShape = RoundedCornerShape(50)

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(LdColors.ViewportBg)
    ) {
        // 1. Vulkan surface: fills the whole screen.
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

        // 3. Small brand chip, top-left.
        Row(
            modifier = Modifier
                .align(Alignment.TopStart)
                .statusBarsPadding()
                .padding(start = 14.dp, top = 10.dp)
                .clip(pillShape)
                .background(Color(0xB8070B12))
                .border(1.dp, LdColors.Stroke, pillShape)
                .padding(horizontal = 11.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            LdIcon(LdIcon.Gem, LdColors.Amber, Modifier.size(15.dp), filled = true)
            Spacer(Modifier.width(7.dp))
            Text(
                "LIGHT DEMEN",
                style = LdType.Badge.copy(letterSpacing = 1.4.sp),
                color = LdColors.TextPrimary
            )
        }

        // 4. Subtle gesture hint, bottom-center.
        Row(
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .navigationBarsPadding()
                .padding(bottom = 14.dp)
                .clip(pillShape)
                .background(Color(0x80060A11))
                .padding(horizontal = 12.dp, vertical = 5.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                "DRAG TO ORBIT  ·  PINCH TO ZOOM  ·  2-FINGER PAN",
                style = LdType.Micro.copy(fontSize = 8.sp, letterSpacing = 0.7.sp),
                color = LdColors.TextMuted,
                maxLines = 1
            )
        }

        // 5. Loading scrim until the cube is uploaded to the GPU.
        if (busy) {
            LoadingOverlay(label = "Loading…", accent = LdColors.Amber)
        }
    }
}

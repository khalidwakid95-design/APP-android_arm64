package com.sagroups.lightdemen.ui

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBarsPadding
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
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import com.sagroups.lightdemen.EngineStatus
import com.sagroups.lightdemen.ModelLoadResult
import com.sagroups.lightdemen.NativeBridge
import com.sagroups.lightdemen.NativeResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import java.io.FileOutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

private val SUPPORTED_EXTENSIONS = setOf(
    "fbx", "obj", "stl", "glb", "gltf", "ply", "dae", "3ds", "off", "x"
)
private const val PREFS_NAME = "lightdemen"
private const val MAX_IMPORT_BYTES = 256L * 1024L * 1024L

// ---------------------------------------------------------------------------
// Entry point: boots the native Vulkan engine, then shows the editor.
// ---------------------------------------------------------------------------

@Composable
fun LightDemenApp() {
    val context = LocalContext.current
    var phase by remember { mutableStateOf(0) } // 0 = booting, 1 = ready, 2 = failed
    var bootError by remember { mutableStateOf<String?>(null) }
    var bootAttempt by remember { mutableIntStateOf(0) }
    var engineSummary by remember { mutableStateOf("") }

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
            is NativeResult.Ok -> {
                engineSummary = result.summary
                phase = 1
            }
            is NativeResult.Error -> {
                bootError = result.message
                phase = 2
            }
        }
    }

    if (phase == 1) {
        LightDemenTheme {
            EditorScreen(engineSummary = engineSummary)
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
// Editor
// ---------------------------------------------------------------------------

@Composable
fun EditorScreen(engineSummary: String) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()

    var mode by remember { mutableIntStateOf(0) }
    var solidStyle by remember { mutableIntStateOf(0) }
    var materialOverride by remember { mutableIntStateOf(0) }
    var renderPreset by remember { mutableIntStateOf(0) }
    var exposure by remember { mutableStateOf(1.0f) }
    var wireframe by remember { mutableStateOf(false) }
    var showGrid by remember { mutableStateOf(true) }
    var autoRotate by remember { mutableStateOf(true) }

    var modelTitle by remember { mutableStateOf("Torus Knot") }
    var modelFormat by remember { mutableStateOf("DEMO") }
    var triangles by remember { mutableIntStateOf(0) }
    var vertices by remember { mutableIntStateOf(0) }
    var meshCount by remember { mutableIntStateOf(0) }
    var materialCount by remember { mutableIntStateOf(0) }
    var textureCount by remember { mutableIntStateOf(0) }

    var fps by remember { mutableIntStateOf(0) }
    var gpuSummary by remember { mutableStateOf(engineSummary) }
    var busy by remember { mutableStateOf(true) }
    var busyLabel by remember { mutableStateOf("Starting viewport…") }
    var snackbar by remember { mutableStateOf<String?>(null) }

    val accent = when (mode) {
        0 -> LdColors.Amber
        1 -> LdColors.Teal
        else -> LdColors.Rose
    }

    fun applyModelStats(result: ModelLoadResult.Success, title: String, format: String) {
        modelTitle = title
        modelFormat = format
        vertices = result.vertices
        triangles = result.triangles
        meshCount = result.meshes
        materialCount = result.materials
        textureCount = result.textures
    }

    val importLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri == null || busy) return@rememberLauncherForActivityResult
        scope.launch {
            busy = true
            busyLabel = "Importing model…"
            delay(80)
            val outcome = withContext(Dispatchers.IO) { importModel(context, uri) }
            when (outcome) {
                is ImportOutcome.Success -> {
                    applyModelStats(outcome.result, outcome.title, outcome.format)
                    snackbar = "Loaded ${outcome.title} · ${formatTriangles(outcome.result.triangles)} tris · ${outcome.result.loadMs} ms"
                }
                is ImportOutcome.Failure -> snackbar = outcome.message
            }
            busy = false
        }
    }

    fun requestImport() {
        if (busy) return
        runCatching {
            importLauncher.launch(arrayOf("*/*"))
        }.onFailure {
            snackbar = "No file picker available on this device"
        }
    }

    // ---- Initial model: last imported file if valid, otherwise the demo knot.
    LaunchedEffect(Unit) {
        busy = true
        busyLabel = "Loading model…"
        delay(40)
        val loaded = withContext(Dispatchers.IO) { loadInitialModel(context) }
        loaded.result?.let { applyModelStats(it, loaded.title, loaded.format) }
        busy = false
        if (loaded.note != null) snackbar = loaded.note
    }

    // ---- Live FPS / GPU polling.
    LaunchedEffect(Unit) {
        while (isActive) {
            delay(850)
            val status = withContext(Dispatchers.IO) { NativeBridge.getStatus() }
            if (status is EngineStatus.Ready) {
                fps = status.fps
                gpuSummary = "${status.gpu} • ${status.api}"
            }
        }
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

    // ---- Auto-dismiss the snackbar pill.
    LaunchedEffect(snackbar) {
        val current = snackbar
        if (current != null) {
            delay(3400)
            if (snackbar == current) snackbar = null
        }
    }

    fun selectMode(next: Int) {
        mode = next
        exposure = 1f
        NativeBridge.nativeSetMode(next)
        NativeBridge.nativeSetExposure(1f)
    }

    fun startScreenshot() {
        if (busy) return
        scope.launch {
            val saved = withContext(Dispatchers.IO) { captureScreenshotToGallery(context) }
            snackbar = if (saved) "Screenshot saved to Pictures/LightDemen" else "Screenshot failed — try again"
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(LdColors.BgTop, LdColors.BgBottom)))
    ) {
        // Soft glow behind the top half of the cockpit.
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(300.dp)
                .align(Alignment.TopCenter)
                .background(
                    Brush.radialGradient(
                        listOf(accent.copy(alpha = 0.08f), Color.Transparent)
                    )
                )
        )

        Column(
            modifier = Modifier
                .fillMaxSize()
                .systemBarsPadding()
                .padding(horizontal = 14.dp)
                .padding(top = 4.dp, bottom = 6.dp)
        ) {
            EditorHeader(
                title = modelTitle,
                subtitle = "$modelTitle · $modelFormat · ${formatTriangles(triangles)} TRIS",
                onImport = { requestImport() }
            )
            Spacer(Modifier.height(6.dp))

            ModeSwitcher(mode = mode, onSelect = { selectMode(it) })
            Spacer(Modifier.height(8.dp))

            ViewportBox(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f),
                mode = mode,
                solidStyle = solidStyle,
                materialOverride = materialOverride,
                renderPreset = renderPreset,
                modelFormat = modelFormat,
                triangles = triangles,
                fps = fps,
                wireframe = wireframe,
                showGrid = showGrid,
                autoRotate = autoRotate,
                busy = busy,
                busyLabel = busyLabel,
                onToggleWire = {
                    wireframe = !wireframe
                    NativeBridge.nativeSetWireframe(wireframe)
                },
                onToggleGrid = {
                    showGrid = !showGrid
                    NativeBridge.nativeSetGrid(showGrid)
                },
                onToggleSpin = {
                    autoRotate = !autoRotate
                    NativeBridge.nativeSetAutoRotate(autoRotate)
                },
                onScreenshot = { startScreenshot() },
                onResetView = { NativeBridge.nativeResetCamera() }
            )

            Spacer(Modifier.height(8.dp))

            ControlPanel(
                mode = mode,
                solidStyle = solidStyle,
                materialOverride = materialOverride,
                renderPreset = renderPreset,
                exposure = exposure,
                onSolidStyle = {
                    solidStyle = it
                    NativeBridge.nativeSetSolidStyle(it)
                },
                onMaterialOverride = {
                    materialOverride = it
                    NativeBridge.nativeSetMaterialOverride(it)
                },
                onRenderPreset = {
                    renderPreset = it
                    NativeBridge.nativeSetRenderPreset(it)
                },
                onExposure = {
                    exposure = it
                    NativeBridge.nativeSetExposure(it)
                }
            )

            Spacer(Modifier.height(8.dp))

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(52.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                GradientButton(
                    text = "IMPORT MODEL",
                    subtitle = "FBX · OBJ · STL · GLB · GLTF · PLY · DAE · 3DS · OFF · X",
                    icon = LdIcon.Import,
                    enabled = !busy,
                    onClick = { requestImport() },
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                )
                Spacer(Modifier.width(8.dp))
                RoundActionButton(
                    icon = LdIcon.Camera,
                    tint = LdColors.Rose,
                    description = "Screenshot",
                    enabled = !busy,
                    onClick = { startScreenshot() }
                )
                Spacer(Modifier.width(8.dp))
                RoundActionButton(
                    icon = LdIcon.Reset,
                    tint = LdColors.TextPrimary,
                    description = "Reset view",
                    onClick = { NativeBridge.nativeResetCamera() }
                )
            }
        }

        // Transient message pill, floating just above the bottom action bar.
        val message = snackbar
        if (message != null) {
            SnackbarPill(
                message = message,
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .systemBarsPadding()
                    .padding(horizontal = 20.dp)
                    .padding(bottom = 80.dp)
            )
        }
    }
}

// ---------------------------------------------------------------------------
// Viewport with GPU surface, gesture layer and floating overlay controls
// ---------------------------------------------------------------------------

@Composable
private fun ViewportBox(
    modifier: Modifier,
    mode: Int,
    solidStyle: Int,
    materialOverride: Int,
    renderPreset: Int,
    modelFormat: String,
    triangles: Int,
    fps: Int,
    wireframe: Boolean,
    showGrid: Boolean,
    autoRotate: Boolean,
    busy: Boolean,
    busyLabel: String,
    onToggleWire: () -> Unit,
    onToggleGrid: () -> Unit,
    onToggleSpin: () -> Unit,
    onScreenshot: () -> Unit,
    onResetView: () -> Unit
) {
    val accent = when (mode) {
        0 -> LdColors.Amber
        1 -> LdColors.Teal
        else -> LdColors.Rose
    }
    val badgeText = when (mode) {
        0 -> "SOLID · " + listOf("STUDIO", "CLAY", "NORMAL").getOrElse(solidStyle) { "STUDIO" }
        1 -> "MATERIAL · " + listOf("ORIGINAL", "PEARL", "AMBER", "TEAL", "RUBY", "OBSIDIAN")
            .getOrElse(materialOverride) { "ORIGINAL" }
        else -> "RENDER · " + listOf("STUDIO", "SUNSET", "NEON").getOrElse(renderPreset) { "STUDIO" }
    }
    val fpsColor = when {
        fps >= 40 -> Color(0xFF5BE38A)
        fps >= 24 -> LdColors.Amber
        else -> LdColors.Rose
    }
    val shape = RoundedCornerShape(24.dp)

    Box(
        modifier = modifier
            .clip(shape)
            .background(LdColors.ViewportBg)
            .border(
                1.dp,
                Brush.linearGradient(
                    listOf(accent.copy(alpha = 0.45f), LdColors.Stroke, LdColors.Stroke)
                ),
                shape
            )
    ) {
        // 1. Vulkan swapchain surface (does not consume touches itself).
        AndroidView(
            factory = { ctx -> VulkanSurfaceView(ctx) },
            modifier = Modifier.fillMaxSize()
        )

        // 2. Compose gesture layer: 1 finger orbit, pinch zoom, 2-finger pan.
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

        // 3. Top readability scrim.
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(86.dp)
                .align(Alignment.TopCenter)
                .background(
                    Brush.verticalGradient(listOf(Color(0x9904080E), Color.Transparent))
                )
        )

        // 4. Top-left badges: current mode + format / triangle count.
        Column(
            modifier = Modifier
                .align(Alignment.TopStart)
                .padding(12.dp)
        ) {
            ViewportBadge(text = badgeText, dotColor = accent)
            Spacer(Modifier.height(6.dp))
            ViewportBadge(
                text = "$modelFormat · ${formatTriangles(triangles)} TRIS",
                dotColor = LdColors.TextMuted
            )
        }

        // 5. Top-right FPS badge.
        ViewportBadge(
            text = if (fps > 0) "$fps FPS" else "-- FPS",
            dotColor = fpsColor,
            modifier = Modifier
                .align(Alignment.TopEnd)
                .padding(12.dp)
        )

        // 6. Right-side tool rail.
        Column(
            modifier = Modifier
                .align(Alignment.CenterEnd)
                .padding(end = 10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            ToolButton(
                icon = LdIcon.Reset,
                active = false,
                accent = LdColors.Amber,
                description = "Reset view",
                onClick = onResetView
            )
            ToolButton(
                icon = LdIcon.Spin,
                active = autoRotate,
                accent = LdColors.Amber,
                description = "Toggle auto rotate",
                onClick = onToggleSpin
            )
            ToolButton(
                icon = LdIcon.Wire,
                active = wireframe,
                accent = LdColors.Teal,
                description = "Toggle wireframe",
                onClick = onToggleWire
            )
            ToolButton(
                icon = LdIcon.Grid,
                active = showGrid,
                accent = LdColors.Amber,
                description = "Toggle ground grid",
                onClick = onToggleGrid
            )
            ToolButton(
                icon = LdIcon.Camera,
                active = false,
                accent = LdColors.Rose,
                description = "Take screenshot",
                onClick = onScreenshot
            )
        }

        // 7. Gesture hint pill.
        Row(
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .padding(bottom = 12.dp)
                .clip(RoundedCornerShape(50))
                .background(Color(0x99060A11))
                .padding(horizontal = 10.dp, vertical = 5.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                "DRAG ORBIT · PINCH ZOOM · 2-FINGER PAN",
                style = LdType.Micro.copy(fontSize = 8.sp, letterSpacing = 0.7.sp, fontWeight = FontWeight.Bold),
                color = LdColors.TextSecondary
            )
        }

        // 8. Blocking loading scrim.
        if (busy) {
            LoadingOverlay(label = busyLabel, accent = accent)
        }
    }
}

// ---------------------------------------------------------------------------
// Model loading helpers
// ---------------------------------------------------------------------------

private data class InitialLoad(
    val result: ModelLoadResult.Success?,
    val title: String,
    val format: String,
    val note: String?
)

private sealed class ImportOutcome {
    data class Success(
        val result: ModelLoadResult.Success,
        val title: String,
        val format: String
    ) : ImportOutcome()

    data class Failure(val message: String) : ImportOutcome()
}

private fun loadInitialModel(context: Context): InitialLoad {
    val dir = File(context.filesDir, "models")
    val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
    val saved = dir.listFiles()?.firstOrNull {
        it.isFile && it.name.startsWith("current_model.")
    }
    if (saved != null) {
        val ext = saved.extension.uppercase(Locale.US).ifEmpty { "MODEL" }
        val title = prefs.getString("model_title", null)
            ?: prettifyName(saved.name.removePrefix("current_model."))
        val result = NativeBridge.loadModel(saved.absolutePath)
        if (result is ModelLoadResult.Success) {
            return InitialLoad(result, title, ext, null)
        }
        // The remembered file is no longer readable; drop it and show the demo.
        saved.delete()
    }
    val demo = NativeBridge.loadDemo()
    return if (demo is ModelLoadResult.Success) {
        InitialLoad(demo, "Torus Knot", "DEMO", null)
    } else {
        val message = (demo as? ModelLoadResult.Failure)?.message ?: "Demo model could not be loaded"
        InitialLoad(null, "Torus Knot", "DEMO", message)
    }
}

private fun importModel(context: Context, uri: Uri): ImportOutcome {
    val resolver = context.contentResolver
    var displayName = "model"
    var sizeHint = -1L
    runCatching {
        resolver.query(
            uri,
            arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE),
            null, null, null
        )?.use { cursor ->
            if (cursor.moveToFirst()) {
                val nameIndex = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (nameIndex >= 0 && !cursor.isNull(nameIndex)) {
                    displayName = cursor.getString(nameIndex) ?: displayName
                }
                val sizeIndex = cursor.getColumnIndex(OpenableColumns.SIZE)
                if (sizeIndex >= 0 && !cursor.isNull(sizeIndex)) {
                    sizeHint = cursor.getLong(sizeIndex)
                }
            }
        }
    }
    if (sizeHint > MAX_IMPORT_BYTES) {
        return ImportOutcome.Failure("File is too large (max 256 MB)")
    }

    var ext = displayName.substringAfterLast('.', "").lowercase(Locale.US)
    if (ext !in SUPPORTED_EXTENSIONS) {
        val mimeExt = runCatching { resolver.getType(uri) }.getOrNull().let { mime ->
            when (mime) {
                "model/gltf-binary" -> "glb"
                "model/gltf+json" -> "gltf"
                "model/stl", "application/sla" -> "stl"
                "model/obj" -> "obj"
                "model/vnd.collada+xml" -> "dae"
                "model/vnd.fbx" -> "fbx"
                "model/ply" -> "ply"
                else -> null
            }
        }
        if (mimeExt != null && (ext.isEmpty() || ext == "bin" || ext.length > 5)) {
            ext = mimeExt
        }
    }
    if (ext !in SUPPORTED_EXTENSIONS) {
        val shown = if (ext.isBlank()) "this file" else ".$ext"
        return ImportOutcome.Failure(
            "Unsupported format ($shown). Use FBX, OBJ, STL, GLB, GLTF, PLY, DAE, 3DS, OFF or X."
        )
    }

    val dir = File(context.filesDir, "models")
    if (!dir.exists() && !dir.mkdirs()) {
        return ImportOutcome.Failure("App storage is not available")
    }
    // Remove stale partial imports.
    dir.listFiles()?.forEach { file ->
        if (file.isFile && file.name.startsWith("import_tmp.")) file.delete()
    }

    val tmp = File(dir, "import_tmp.$ext")
    var total = 0L
    try {
        val input = resolver.openInputStream(uri)
            ?: return ImportOutcome.Failure("Could not open the selected file")
        input.use { source ->
            FileOutputStream(tmp).use { sink ->
                val buffer = ByteArray(128 * 1024)
                while (true) {
                    val read = source.read(buffer)
                    if (read < 0) break
                    total += read
                    if (total > MAX_IMPORT_BYTES) {
                        tmp.delete()
                        return ImportOutcome.Failure("File is too large (max 256 MB)")
                    }
                    sink.write(buffer, 0, read)
                }
            }
        }
    } catch (t: Throwable) {
        tmp.delete()
        return ImportOutcome.Failure("Could not copy the file: ${t.message ?: "read error"}")
    }
    if (total <= 0L) {
        tmp.delete()
        return ImportOutcome.Failure("The selected file is empty")
    }

    val result = NativeBridge.loadModel(tmp.absolutePath)
    if (result is ModelLoadResult.Failure) {
        tmp.delete()
        return ImportOutcome.Failure(
            "Couldn't load ${displayName.take(28)}: ${sanitizeMessage(result.message)}"
        )
    }
    result as ModelLoadResult.Success

    // Parsing succeeded: remember this file as the current model for next launch.
    dir.listFiles()?.forEach { file ->
        if (file.isFile && file.name.startsWith("current_model.")) file.delete()
    }
    val finalFile = File(dir, "current_model.$ext")
    if (!tmp.renameTo(finalFile)) {
        runCatching {
            tmp.copyTo(finalFile, overwrite = true)
            tmp.delete()
        }
    }

    val title = prettifyName(displayName.substringBeforeLast('.', displayName))
    context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)
        .edit()
        .putString("model_title", title)
        .apply()

    return ImportOutcome.Success(result, title, ext.uppercase(Locale.US))
}

private fun sanitizeMessage(raw: String): String {
    val clean = raw
        .replace('\n', ' ')
        .replace('\r', ' ')
        .replace(Regex("\\s+"), " ")
        .trim()
    return if (clean.length > 140) clean.take(137) + "…" else clean
}

private fun prettifyName(raw: String): String {
    val cleaned = raw
        .replace('_', ' ')
        .replace('-', ' ')
        .replace(Regex("\\s+"), " ")
        .trim()
    if (cleaned.isEmpty()) return "Imported Model"
    val words = cleaned.split(' ')
        .filter { it.isNotEmpty() }
        .map { word -> word.replaceFirstChar { ch -> ch.uppercaseChar() } }
    val joined = words.joinToString(" ")
    return if (joined.length > 24) joined.take(23).trimEnd() + "…" else joined
}

private fun formatTriangles(count: Int): String = when {
    count >= 1_000_000 -> String.format(Locale.US, "%.2fM", count / 1_000_000f)
    count >= 100_000 -> String.format(Locale.US, "%.0fK", count / 1000f)
    count >= 1_000 -> String.format(Locale.US, "%.1fK", count / 1000f)
    else -> count.toString()
}

// ---------------------------------------------------------------------------
// Screenshot: native Vulkan readback -> PNG -> MediaStore (Pictures/LightDemen)
// ---------------------------------------------------------------------------

private fun captureScreenshotToGallery(context: Context): Boolean {
    val shotsDir = File(context.cacheDir, "shots").apply { mkdirs() }
    val shotFile = File(shotsDir, "shot_${System.currentTimeMillis()}.png")
    if (shotFile.exists()) shotFile.delete()

    val queued = runCatching {
        NativeBridge.nativeRequestScreenshot(shotFile.absolutePath)
    }.getOrDefault(false)
    if (!queued) return false

    // The native render thread writes the PNG on its next rendered frame.
    val deadline = System.currentTimeMillis() + 2500L
    while (System.currentTimeMillis() < deadline) {
        if (shotFile.exists() && shotFile.length() > 0L) break
        Thread.sleep(40L)
    }
    if (!shotFile.exists() || shotFile.length() == 0L) {
        shotFile.delete()
        return false
    }

    val resolver = context.contentResolver
    val stamp = SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date())
    val values = ContentValues().apply {
        put(MediaStore.Images.Media.DISPLAY_NAME, "LightDemen_$stamp.png")
        put(MediaStore.Images.Media.MIME_TYPE, "image/png")
        put(MediaStore.Images.Media.RELATIVE_PATH, Environment.DIRECTORY_PICTURES + "/LightDemen")
        put(MediaStore.Images.Media.IS_PENDING, 1)
    }
    val collection = MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
    val item = runCatching { resolver.insert(collection, values) }.getOrNull()
    if (item == null) {
        shotFile.delete()
        return false
    }

    val written = runCatching {
        val out = resolver.openOutputStream(item) ?: error("No output stream")
        out.use { sink ->
            shotFile.inputStream().use { source -> source.copyTo(sink) }
        }
    }.isSuccess

    if (!written) {
        runCatching { resolver.delete(item, null, null) }
        shotFile.delete()
        return false
    }

    val finished = ContentValues().apply {
        put(MediaStore.Images.Media.IS_PENDING, 0)
    }
    runCatching { resolver.update(item, finished, null, null) }
    shotFile.delete()
    return true
}

package com.sagroups.lightdemen

import android.view.Surface

/**
 * Thin JNI bridge to the C++ / Vulkan engine (liblightdemen.so).
 *
 * All renderer methods are internally synchronized on the native side, so they
 * can be called from the UI thread while the native render thread is running.
 */
object NativeBridge {
    init {
        System.loadLibrary("lightdemen")
    }

    external fun nativeCreate(): String
    external fun nativeDestroy()

    external fun nativeSurfaceCreated(surface: Surface)
    external fun nativeSurfaceDestroyed()
    external fun nativeSurfaceChanged(width: Int, height: Int)
    external fun nativeSetActive(active: Boolean)

    external fun nativeLoadModel(path: String): String
    external fun nativeLoadDemo(): String

    external fun nativeSetMode(mode: Int)
    external fun nativeSetWireframe(enabled: Boolean)
    external fun nativeSetGrid(enabled: Boolean)
    external fun nativeSetAutoRotate(enabled: Boolean)
    external fun nativeSetSolidStyle(style: Int)
    external fun nativeSetMaterialOverride(index: Int)
    external fun nativeSetRenderPreset(preset: Int)
    external fun nativeSetExposure(exposure: Float)

    external fun nativeOrbit(dx: Float, dy: Float)
    external fun nativeZoom(scale: Float)
    external fun nativePan(dxNorm: Float, dyNorm: Float)
    external fun nativeResetCamera()

    external fun nativeRequestScreenshot(path: String): Boolean
    external fun nativeGetStatus(): String

    // ---- Kotlin-friendly wrappers -------------------------------------------------

    fun create(): NativeResult {
        return try {
            NativeResult.parse(nativeCreate())
        } catch (t: Throwable) {
            NativeResult.Error("Native engine failed to start: ${t.message ?: t.javaClass.simpleName}")
        }
    }

    fun loadModel(path: String): ModelLoadResult {
        return try {
            ModelLoadResult.parse(nativeLoadModel(path))
        } catch (t: Throwable) {
            ModelLoadResult.Failure("Model loader crashed: ${t.message ?: t.javaClass.simpleName}")
        }
    }

    fun loadDemo(): ModelLoadResult {
        return try {
            ModelLoadResult.parse(nativeLoadDemo())
        } catch (t: Throwable) {
            ModelLoadResult.Failure("Demo loader crashed: ${t.message ?: t.javaClass.simpleName}")
        }
    }

    fun getStatus(): EngineStatus {
        return try {
            val parts = nativeGetStatus().split("|")
            if (parts.size >= 4 && parts[0] == "OK") {
                EngineStatus.Ready(fps = parts[1].toIntOrNull() ?: 0, gpu = parts[2], api = parts[3])
            } else {
                EngineStatus.NotReady(parts.getOrElse(1) { "Engine not ready" })
            }
        } catch (t: Throwable) {
            EngineStatus.NotReady(t.message ?: "Status unavailable")
        }
    }
}

sealed class NativeResult {
    data class Ok(val summary: String) : NativeResult()
    data class Error(val message: String) : NativeResult()
    companion object {
        fun parse(raw: String): NativeResult {
            val parts = raw.split("|", limit = 2)
            return if (parts.size == 2 && parts[0] == "OK") Ok(parts[1])
            else Error(parts.getOrElse(1) { "Unknown engine error" })
        }
    }
}

sealed class ModelLoadResult {
    data class Success(
        val vertices: Int,
        val triangles: Int,
        val meshes: Int,
        val materials: Int,
        val textures: Int,
        val loadMs: Long
    ) : ModelLoadResult()

    data class Failure(val message: String) : ModelLoadResult()

    companion object {
        fun parse(raw: String): ModelLoadResult {
            val parts = raw.split("|")
            if (parts.size >= 7 && parts[0] == "OK") {
                return Success(
                    vertices = parts[1].toIntOrNull() ?: 0,
                    triangles = parts[2].toIntOrNull() ?: 0,
                    meshes = parts[3].toIntOrNull() ?: 0,
                    materials = parts[4].toIntOrNull() ?: 0,
                    textures = parts[5].toIntOrNull() ?: 0,
                    loadMs = parts[6].toLongOrNull() ?: 0L
                )
            }
            val message = if (parts.size >= 2 && parts[0] == "ERR") {
                parts.drop(1).joinToString("|").ifBlank { "Model could not be loaded" }
            } else {
                "Model could not be loaded"
            }
            return Failure(message)
        }
    }
}

sealed class EngineStatus {
    data class Ready(val fps: Int, val gpu: String, val api: String) : EngineStatus()
    data class NotReady(val message: String) : EngineStatus()
}

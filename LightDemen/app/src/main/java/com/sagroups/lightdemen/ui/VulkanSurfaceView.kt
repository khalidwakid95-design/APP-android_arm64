package com.sagroups.lightdemen.ui

import android.content.Context
import android.graphics.PixelFormat
import android.view.SurfaceHolder
import android.view.SurfaceView
import com.sagroups.lightdemen.NativeBridge

/**
 * Hosts the Vulkan swapchain surface.
 *
 * Touch gestures are NOT handled here: the Compose layer above this view owns
 * pointer input (orbit / pinch zoom / two-finger pan) and forwards them to the
 * native renderer. Keeping the SurfaceView non-clickable lets Compose overlays
 * (badges, tool rail, loading scrim) receive taps.
 */
class VulkanSurfaceView(context: Context) : SurfaceView(context), SurfaceHolder.Callback {

    private var surfaceReady = false

    init {
        holder.addCallback(this)
        holder.setFormat(PixelFormat.RGBA_8888)
        isClickable = false
        isFocusable = false
        keepScreenOn = true
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        surfaceReady = true
        NativeBridge.nativeSurfaceCreated(holder.surface)
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
        if (surfaceReady) {
            NativeBridge.nativeSurfaceChanged(width, height)
        }
    }

    override fun surfaceDestroyed(holder: SurfaceHolder) {
        surfaceReady = false
        NativeBridge.nativeSurfaceDestroyed()
    }
}

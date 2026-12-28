package com.epai.oblender

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.Settings
import android.util.Log
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import com.epai.oblfiles.InstallOBLFiles

class LauncherActivity : ComponentActivity() {
    companion object {
        private const val TAG = "OBL.Launcher"
        private const val SPLASH_MIN_MS = 1500L
    }

    private var homePath: String = ""
    private var configPath: String = ""
    private var pathsReady: Boolean = false
    private var launched: Boolean = false
    private var warmRestart: Boolean = false
    private val mainHandler = Handler(Looper.getMainLooper())
    private val startedAt = SystemClock.elapsedRealtime()

    private val storagePermissionLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) {
        Log.d(TAG, "storage permission result received")
        onPermissionResult()
    }

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) {
        Log.d(TAG, "permission result: $it")
        onPermissionResult()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Log.d(TAG, "onCreate")

        ScreenUtils.fullScreen(window)

        warmRestart = isWarmRestart() && checkStoragePermission()
        Log.d(TAG, "warmRestart=$warmRestart")

        val fromIntent = intent
        if (fromIntent != null && fromIntent.hasExtra("HomePath")) {
            homePath = fromIntent.getStringExtra("HomePath") ?: ""
            configPath = fromIntent.getStringExtra("ConfigPath") ?: ""
            pathsReady = true
            Log.d(TAG, "paths from intent: home=$homePath config=$configPath")
        }

        if (!warmRestart) {
            setContent {
                SplashContent()
            }
        }

        if (pathsReady) {
            if (warmRestart) launchBlender() else scheduleLaunch()
        } else {
            checkAndProceed()
        }
    }

    /** True when the app was recently backgrounded and Android restarted it. */
    private fun isWarmRestart(): Boolean {
        return try {
            val prefs = getSharedPreferences("obl_session", android.content.Context.MODE_PRIVATE)
            val last = prefs.getLong("last_pause_ms", 0L)
            last > 0L && System.currentTimeMillis() - last in 0..(30 * 60 * 1000L)
        } catch (e: Exception) {
            false
        }
    }

    override fun onResume() {
        super.onResume()
        // If the user grants storage permission from system settings, proceed automatically.
        if (!pathsReady && !launched && checkStoragePermission()) {
            installOBLFiles()
        }
    }

    override fun onDestroy() {
        mainHandler.removeCallbacksAndMessages(null)
        super.onDestroy()
    }

    private fun onPermissionResult() {
        if (pathsReady) {
            scheduleLaunch()
            return
        }
        if (checkStoragePermission()) {
            Log.d(TAG, "permission granted after request")
            installOBLFiles()
        } else {
            Log.d(TAG, "permission still denied after request")
            Toast.makeText(this, "Storage permission required", Toast.LENGTH_LONG).show()
        }
    }

    private fun checkAndProceed() {
        if (checkStoragePermission()) {
            Log.d(TAG, "storage permission already granted")
            installOBLFiles()
        } else {
            Log.d(TAG, "requesting storage permission")
            requestStoragePermission()
        }
    }

    private fun checkStoragePermission(): Boolean {
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            Environment.isExternalStorageManager()
        } else {
            ContextCompat.checkSelfPermission(this, Manifest.permission.WRITE_EXTERNAL_STORAGE) ==
                    PackageManager.PERMISSION_GRANTED
        }
    }

    private fun requestStoragePermission() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            val intent = Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION)
            intent.data = Uri.parse("package:$packageName")
            storagePermissionLauncher.launch(intent)
        } else {
            permissionLauncher.launch(Manifest.permission.WRITE_EXTERNAL_STORAGE)
        }
    }

    private fun installOBLFiles() {
        if (pathsReady) {
            scheduleLaunch()
            return
        }
        Log.d(TAG, "installing OBL files")
        try {
            val installOBLFiles = InstallOBLFiles()
            val oblFilePath = installOBLFiles.installOBLFiles(this)
            homePath = oblFilePath.mStringHomePath
            configPath = oblFilePath.mStringConfigPath
            pathsReady = true
            Log.d(TAG, "installed: home=$homePath config=$configPath")
            if (warmRestart) launchBlender() else scheduleLaunch()
        } catch (e: Exception) {
            Log.e(TAG, "installOBLFiles failed", e)
            Toast.makeText(this, "Failed to install files: ${e.message}", Toast.LENGTH_LONG).show()
        }
    }

    private fun scheduleLaunch() {
        if (launched) return
        val elapsed = SystemClock.elapsedRealtime() - startedAt
        val delay = (SPLASH_MIN_MS - elapsed).coerceAtLeast(0L)
        mainHandler.postDelayed({ launchBlender() }, delay)
    }

    private fun launchBlender() {
        if (launched || isFinishing || isDestroyed) return
        if (!pathsReady) return
        launched = true
        Log.d(TAG, "launchBlender() called, home='$homePath' config='$configPath'")
        try {
            val intent = Intent(this, OBLNativeActivity::class.java).apply {
                putExtra("HomePath", homePath)
                putExtra("ConfigPath", configPath)
            }
            Log.d(TAG, "starting OBLNativeActivity...")
            startActivity(intent)
            finish()
        } catch (e: Exception) {
            launched = false
            Log.e(TAG, "launchBlender failed", e)
        }
    }

    @Composable
    private fun SplashContent() {
        MaterialTheme(
            colorScheme = darkColorScheme(
                primary = Color(0xFFFF9800),
                background = Color(0xFF0B0F14),
                surface = Color(0xFF121821),
                onPrimary = Color.White,
                onBackground = Color.White,
                onSurface = Color.White,
            )
        ) {
            SplashScreen()
        }
    }
}

@Composable
private fun SplashScreen() {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(
                Brush.verticalGradient(
                    colors = listOf(
                        Color(0xFF0B0F14),
                        Color(0xFF111B26),
                        Color(0xFF0B0F14),
                    )
                )
            ),
        contentAlignment = Alignment.Center
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center,
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 32.dp)
        ) {
            Text(
                text = "Produced By SA Groups",
                fontSize = 42.sp,
                fontWeight = FontWeight.Bold,
                color = Color.White,
                textAlign = TextAlign.Center,
                letterSpacing = 1.5.sp,
            )
            Spacer(modifier = Modifier.height(18.dp))
            Box(
                modifier = Modifier
                    .width(140.dp)
                    .height(3.dp)
                    .background(
                        Brush.horizontalGradient(
                            colors = listOf(
                                Color.Transparent,
                                Color(0xFFFF9800),
                                Color.Transparent
                            )
                        )
                    )
            )
        }
    }
}

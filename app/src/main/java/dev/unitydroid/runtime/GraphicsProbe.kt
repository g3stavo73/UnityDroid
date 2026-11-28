package dev.unitydroid.runtime

import android.app.ActivityManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build

/**
 * Reads what the device actually advertises. Nothing here needs a GL or Vulkan
 * context, so it is safe to call before the surface exists; the real context
 * creation happens later and a driver that advertises Vulkan but fails to
 * initialize is reported by the runtime as a failure, not silently retried.
 */
object GraphicsProbe {

    fun probe(context: Context): RuntimeCapabilities {
        val packageManager = context.packageManager
        val activityManager = context.getSystemService(ActivityManager::class.java)
        val glEsVersion = activityManager?.deviceConfigurationInfo?.reqGlEsVersion ?: 0
        val openglEs3 = glEsVersion >= 0x00030000
        val vulkan = Build.VERSION.SDK_INT >= Build.VERSION_CODES.N &&
            packageManager.hasSystemFeature(PackageManager.FEATURE_VULKAN_HARDWARE_VERSION)

        return RuntimeCapabilities(
            vulkan = vulkan,
            openglEs3 = openglEs3,
            deviceName = listOf(Build.MANUFACTURER, Build.MODEL, Build.DEVICE, Build.HARDWARE)
                .joinToString("/"),
        )
    }
}

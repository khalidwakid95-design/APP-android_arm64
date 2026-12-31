package com.sagroups.lightdemen.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp

object LdColors {
    val BgTop = Color(0xFF05070C)
    val BgBottom = Color(0xFF0B111B)
    val Panel = Color(0xFF0E1521)
    val PanelRaised = Color(0xFF131C2B)
    val ViewportBg = Color(0xFF070B12)
    val Stroke = Color(0x1FFFFFFF)
    val StrokeStrong = Color(0x33FFFFFF)

    val TextPrimary = Color(0xFFF1F5FB)
    val TextSecondary = Color(0xFF8D9AB0)
    val TextMuted = Color(0xFF5D6A80)

    val Amber = Color(0xFFFFB454)
    val AmberDeep = Color(0xFFFF8A3D)
    val Coral = Color(0xFFFF5E3A)
    val Teal = Color(0xFF3AD7C5)
    val TealDeep = Color(0xFF17A5A0)
    val Rose = Color(0xFFFF6B8B)
    val RoseDeep = Color(0xFFE0447A)
    val Violet = Color(0xFF8A7BFF)

    val Scrim = Color(0xCC05080E)
    val ChipBg = Color(0x14FFFFFF)
    val ChipBgActive = Color(0x26FFFFFF)
}

private val LdColorScheme = darkColorScheme(
    primary = LdColors.Amber,
    onPrimary = Color(0xFF1A1002),
    secondary = LdColors.Teal,
    onSecondary = Color(0xFF03110F),
    tertiary = LdColors.Rose,
    background = LdColors.BgTop,
    surface = LdColors.Panel,
    onBackground = LdColors.TextPrimary,
    onSurface = LdColors.TextPrimary,
    error = Color(0xFFFF6B6B)
)

object LdType {
    val Brand = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Black,
        fontSize = 17.sp,
        letterSpacing = 2.2.sp,
        color = LdColors.TextPrimary
    )
    val Title = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Bold,
        fontSize = 14.sp,
        letterSpacing = 0.2.sp,
        color = LdColors.TextPrimary
    )
    val Body = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Medium,
        fontSize = 12.sp,
        letterSpacing = 0.1.sp,
        color = LdColors.TextSecondary
    )
    val Label = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.Bold,
        fontSize = 10.sp,
        letterSpacing = 1.4.sp,
        color = LdColors.TextSecondary
    )
    val Micro = TextStyle(
        fontFamily = FontFamily.Monospace,
        fontWeight = FontWeight.Medium,
        fontSize = 9.5.sp,
        letterSpacing = 0.5.sp,
        color = LdColors.TextSecondary
    )
    val Badge = TextStyle(
        fontFamily = FontFamily.Monospace,
        fontWeight = FontWeight.Bold,
        fontSize = 10.sp,
        letterSpacing = 0.6.sp,
        color = LdColors.TextPrimary
    )
    val Button = TextStyle(
        fontFamily = FontFamily.SansSerif,
        fontWeight = FontWeight.ExtraBold,
        fontSize = 13.sp,
        letterSpacing = 0.8.sp,
        color = Color(0xFF1B1104)
    )
}

@Composable
fun LightDemenTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = LdColorScheme,
        typography = Typography(),
        content = content
    )
}

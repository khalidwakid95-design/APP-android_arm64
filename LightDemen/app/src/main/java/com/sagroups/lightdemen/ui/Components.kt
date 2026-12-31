package com.sagroups.lightdemen.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Locale

// ---------------------------------------------------------------------------
// Boot screen
// ---------------------------------------------------------------------------

@Composable
fun BootScreen(failedMessage: String?, onRetry: () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(LdColors.BgTop, LdColors.BgBottom))),
        contentAlignment = Alignment.Center
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 30.dp)
        ) {
            Box(
                modifier = Modifier
                    .size(76.dp)
                    .clip(RoundedCornerShape(24.dp))
                    .background(Brush.linearGradient(listOf(LdColors.Amber, LdColors.Coral))),
                contentAlignment = Alignment.Center
            ) {
                LdIcon(LdIcon.Gem, Color(0xFF170D03), Modifier.size(44.dp), filled = true)
            }
            Spacer(Modifier.height(18.dp))
            Text(
                "LIGHT DEMEN",
                style = LdType.Brand.copy(fontSize = 24.sp, letterSpacing = 3.sp)
            )
            Spacer(Modifier.height(6.dp))
            Text(
                "C++ · VULKAN · PBR VIEWPORT",
                style = LdType.Micro.copy(letterSpacing = 1.6.sp),
                color = LdColors.TextMuted
            )
            Spacer(Modifier.height(38.dp))

            if (failedMessage == null) {
                CircularProgressIndicator(
                    color = LdColors.Amber,
                    strokeWidth = 2.5.dp,
                    modifier = Modifier.size(30.dp)
                )
                Spacer(Modifier.height(16.dp))
                Text(
                    "Starting Vulkan engine…",
                    style = LdType.Title.copy(fontWeight = FontWeight.SemiBold),
                    color = LdColors.TextPrimary
                )
                Spacer(Modifier.height(6.dp))
                Text(
                    "Preparing GPU device, pipelines and shaders",
                    style = LdType.Body,
                    color = LdColors.TextSecondary,
                    textAlign = TextAlign.Center
                )
            } else {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(18.dp))
                        .background(LdColors.Panel)
                        .border(1.dp, LdColors.Rose.copy(alpha = 0.35f), RoundedCornerShape(18.dp))
                        .padding(16.dp),
                    horizontalAlignment = Alignment.CenterHorizontally
                ) {
                    Text("VULKAN ENGINE UNAVAILABLE", style = LdType.Label, color = LdColors.Rose)
                    Spacer(Modifier.height(8.dp))
                    Text(
                        failedMessage,
                        style = LdType.Body,
                        color = LdColors.TextPrimary,
                        textAlign = TextAlign.Center
                    )
                }
                Spacer(Modifier.height(20.dp))
                GradientButton(
                    text = "RETRY",
                    onClick = onRetry,
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(50.dp)
                )
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Header / mode switcher
// ---------------------------------------------------------------------------

@Composable
fun EditorHeader(
    title: String,
    subtitle: String,
    onImport: () -> Unit,
    modifier: Modifier = Modifier
) {
    Row(
        modifier = modifier.fillMaxWidth().height(50.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(38.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(Brush.linearGradient(listOf(LdColors.Amber, LdColors.Coral))),
            contentAlignment = Alignment.Center
        ) {
            LdIcon(LdIcon.Gem, Color(0xFF170D03), Modifier.size(22.dp), filled = true)
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text("LIGHT DEMEN", style = LdType.Brand, maxLines = 1)
            Spacer(Modifier.height(1.dp))
            Text(
                subtitle,
                style = LdType.Micro,
                color = LdColors.TextSecondary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
        }
        Spacer(Modifier.width(8.dp))
        RoundActionButton(
            icon = LdIcon.Import,
            tint = LdColors.Amber,
            size = 40,
            description = "Import model",
            onClick = onImport
        )
    }
}

@Composable
fun ModeSwitcher(mode: Int, onSelect: (Int) -> Unit, modifier: Modifier = Modifier) {
    val labels = listOf("Solid", "Material", "Render")
    val accents = listOf(LdColors.Amber, LdColors.Teal, LdColors.Rose)
    Row(
        modifier = modifier
            .fillMaxWidth()
            .height(44.dp)
            .clip(RoundedCornerShape(16.dp))
            .background(LdColors.Panel)
            .border(1.dp, LdColors.Stroke, RoundedCornerShape(16.dp))
            .padding(4.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        labels.forEachIndexed { index, label ->
            val selected = mode == index
            val accent = accents[index]
            val shape = RoundedCornerShape(12.dp)
            Row(
                modifier = Modifier
                    .weight(1f)
                    .fillMaxHeight()
                    .clip(shape)
                    .background(if (selected) accent.copy(alpha = 0.15f) else Color.Transparent)
                    .then(
                        if (selected) Modifier.border(1.dp, accent.copy(alpha = 0.55f), shape)
                        else Modifier
                    )
                    .clickable { onSelect(index) },
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Box(
                    Modifier
                        .size(7.dp)
                        .clip(CircleShape)
                        .background(if (selected) accent else LdColors.TextMuted)
                )
                Spacer(Modifier.width(7.dp))
                Text(
                    label,
                    fontSize = 12.5.sp,
                    fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
                    color = if (selected) accent else LdColors.TextSecondary,
                    letterSpacing = 0.4.sp
                )
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Viewport overlays
// ---------------------------------------------------------------------------

@Composable
fun ViewportBadge(
    text: String,
    dotColor: Color,
    modifier: Modifier = Modifier,
    textColor: Color = LdColors.TextPrimary
) {
    val shape = RoundedCornerShape(50)
    Row(
        modifier = modifier
            .clip(shape)
            .background(Color(0xB8070B12))
            .border(1.dp, LdColors.Stroke, shape)
            .padding(horizontal = 9.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(Modifier.size(6.dp).clip(CircleShape).background(dotColor))
        Spacer(Modifier.width(6.dp))
        Text(text, style = LdType.Badge, color = textColor, maxLines = 1)
    }
}

@Composable
fun ToolButton(
    icon: LdIcon,
    active: Boolean,
    accent: Color,
    description: String,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(13.dp)
    Box(
        modifier = Modifier
            .size(40.dp)
            .clip(shape)
            .background(if (active) accent.copy(alpha = 0.20f) else Color(0xCC080D15))
            .border(1.dp, if (active) accent.copy(alpha = 0.70f) else LdColors.Stroke, shape)
            .clickable(onClick = onClick)
            .semantics { contentDescription = description },
        contentAlignment = Alignment.Center
    ) {
        LdIcon(icon, if (active) accent else LdColors.TextPrimary, Modifier.size(20.dp))
    }
}

@Composable
fun LoadingOverlay(label: String, accent: Color) {
    val interaction = remember { MutableInteractionSource() }
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(LdColors.Scrim)
            .clickable(interactionSource = interaction, indication = null) { /* block touches */ },
        contentAlignment = Alignment.Center
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            CircularProgressIndicator(
                color = accent,
                strokeWidth = 2.5.dp,
                modifier = Modifier.size(30.dp)
            )
            Spacer(Modifier.height(12.dp))
            Text(label, style = LdType.Title, color = LdColors.TextPrimary)
        }
    }
}

// ---------------------------------------------------------------------------
// Mode-specific control panels
// ---------------------------------------------------------------------------

private data class SwatchItem(val label: String, val brush: Brush)

@Composable
fun ControlPanel(
    mode: Int,
    solidStyle: Int,
    materialOverride: Int,
    renderPreset: Int,
    exposure: Float,
    onSolidStyle: (Int) -> Unit,
    onMaterialOverride: (Int) -> Unit,
    onRenderPreset: (Int) -> Unit,
    onExposure: (Float) -> Unit,
    modifier: Modifier = Modifier
) {
    Box(
        modifier = modifier
            .fillMaxWidth()
            .height(128.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(Brush.verticalGradient(listOf(LdColors.PanelRaised, LdColors.Panel)))
            .border(1.dp, LdColors.Stroke, RoundedCornerShape(22.dp))
            .padding(horizontal = 14.dp, vertical = 11.dp)
    ) {
        when (mode) {
            0 -> SolidPanel(solidStyle, onSolidStyle)
            1 -> MaterialPanel(materialOverride, onMaterialOverride)
            else -> RenderPanel(renderPreset, exposure, onRenderPreset, onExposure)
        }
    }
}

@Composable
private fun PanelHeading(title: String, trailing: String, trailingColor: Color) {
    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
        Text(title, style = LdType.Label)
        Spacer(Modifier.weight(1f))
        Text(
            trailing,
            style = LdType.Micro,
            color = trailingColor,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis
        )
    }
}

@Composable
private fun SolidPanel(selected: Int, onSelect: (Int) -> Unit) {
    val labels = listOf("Studio", "Clay", "Normal")
    val descs = listOf("Neutral clay", "Warm terracotta", "View-space normals")
    val swatches = listOf(
        Brush.linearGradient(listOf(Color(0xFFE8ECF3), Color(0xFF9AA6BC), Color(0xFF4E5C77))),
        Brush.linearGradient(listOf(Color(0xFFE08A5C), Color(0xFFB45A33), Color(0xFF7A3518))),
        Brush.linearGradient(listOf(Color(0xFF6BE38A), Color(0xFF4F7CFF), Color(0xFFFF5B7E)))
    )
    Column(
        modifier = Modifier.fillMaxSize(),
        verticalArrangement = Arrangement.SpaceBetween
    ) {
        PanelHeading("SOLID SHADING", descs.getOrElse(selected) { descs[0] }, LdColors.Amber.copy(alpha = 0.9f))
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            labels.forEachIndexed { i, label ->
                val sel = i == selected
                val shape = RoundedCornerShape(13.dp)
                Row(
                    modifier = Modifier
                        .weight(1f)
                        .height(48.dp)
                        .clip(shape)
                        .background(if (sel) LdColors.Amber.copy(alpha = 0.14f) else LdColors.ChipBg)
                        .border(
                            1.dp,
                            if (sel) LdColors.Amber.copy(alpha = 0.6f) else LdColors.Stroke,
                            shape
                        )
                        .clickable { onSelect(i) },
                    horizontalArrangement = Arrangement.Center,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Box(
                        Modifier
                            .size(14.dp)
                            .clip(CircleShape)
                            .background(swatches[i])
                    )
                    Spacer(Modifier.width(7.dp))
                    Text(
                        label,
                        fontSize = 12.5.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = if (sel) LdColors.Amber else LdColors.TextSecondary
                    )
                }
            }
        }
    }
}

@Composable
private fun MaterialPanel(selected: Int, onSelect: (Int) -> Unit) {
    val swatches = listOf(
        SwatchItem(
            "Original",
            Brush.sweepGradient(
                listOf(LdColors.Amber, LdColors.Teal, LdColors.Rose, LdColors.Violet, LdColors.Amber)
            )
        ),
        SwatchItem(
            "Pearl",
            Brush.linearGradient(listOf(Color(0xFFFBFBFD), Color(0xFFB9BFCC), Color(0xFF7C8494)))
        ),
        SwatchItem(
            "Amber",
            Brush.linearGradient(listOf(Color(0xFFFFC978), Color(0xFFFF8A3D), Color(0xFFB7540F)))
        ),
        SwatchItem(
            "Teal",
            Brush.linearGradient(listOf(Color(0xFF7BF2E4), Color(0xFF1FB8B0), Color(0xFF0A666B)))
        ),
        SwatchItem(
            "Ruby",
            Brush.linearGradient(listOf(Color(0xFFFF8098), Color(0xFFD61F45), Color(0xFF6C0A20)))
        ),
        SwatchItem(
            "Obsidian",
            Brush.linearGradient(listOf(Color(0xFF454D5E), Color(0xFF161A22), Color(0xFF04060A)))
        )
    )
    Column(
        modifier = Modifier.fillMaxSize(),
        verticalArrangement = Arrangement.SpaceBetween
    ) {
        PanelHeading(
            "MATERIAL",
            if (selected == 0) "Original model materials" else "Override preview",
            LdColors.Teal.copy(alpha = 0.9f)
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.Top
        ) {
            swatches.forEachIndexed { i, item ->
                val sel = i == selected
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    modifier = Modifier.clickable { onSelect(i) }
                ) {
                    Box(
                        modifier = Modifier
                            .size(40.dp)
                            .clip(CircleShape)
                            .border(
                                2.dp,
                                if (sel) LdColors.Teal else Color.Transparent,
                                CircleShape
                            )
                            .padding(4.dp)
                            .clip(CircleShape)
                            .background(item.brush)
                            .then(
                                if (sel) Modifier
                                else Modifier.border(1.dp, LdColors.StrokeStrong, CircleShape)
                            )
                    )
                    Spacer(Modifier.height(3.dp))
                    Text(
                        item.label,
                        fontSize = 8.5.sp,
                        fontWeight = if (sel) FontWeight.Bold else FontWeight.Medium,
                        color = if (sel) LdColors.Teal else LdColors.TextSecondary,
                        maxLines = 1
                    )
                }
            }
        }
    }
}

@Composable
private fun RenderPanel(
    preset: Int,
    exposure: Float,
    onPreset: (Int) -> Unit,
    onExposure: (Float) -> Unit
) {
    val labels = listOf("Studio", "Sunset", "Neon")
    val descs = listOf("Neutral studio light", "Golden hour glow", "Cyberpunk rim light")
    val brushes = listOf(
        Brush.linearGradient(listOf(Color(0xFFFFE0B0), Color(0xFF5B6E96), Color(0xFF141A28))),
        Brush.linearGradient(listOf(Color(0xFFFFC48A), Color(0xFFFF5E2E), Color(0xFF4A1E6E))),
        Brush.linearGradient(listOf(Color(0xFF59E6FF), Color(0xFF8A5CFF), Color(0xFFFF3D9A)))
    )
    Column(
        modifier = Modifier.fillMaxSize(),
        verticalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        PanelHeading(
            "RENDER STYLE",
            descs.getOrElse(preset) { descs[0] },
            LdColors.Rose.copy(alpha = 0.95f)
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            labels.forEachIndexed { i, label ->
                val sel = i == preset
                val shape = RoundedCornerShape(12.dp)
                Row(
                    modifier = Modifier
                        .weight(1f)
                        .height(40.dp)
                        .clip(shape)
                        .background(if (sel) LdColors.Rose.copy(alpha = 0.14f) else LdColors.ChipBg)
                        .border(
                            1.dp,
                            if (sel) LdColors.Rose.copy(alpha = 0.6f) else LdColors.Stroke,
                            shape
                        )
                        .clickable { onPreset(i) },
                    horizontalArrangement = Arrangement.Center,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Box(Modifier.size(13.dp).clip(CircleShape).background(brushes[i]))
                    Spacer(Modifier.width(7.dp))
                    Text(
                        label,
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold,
                        color = if (sel) LdColors.Rose else LdColors.TextSecondary
                    )
                }
            }
        }
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.fillMaxWidth()
        ) {
            Text("EXPOSURE", style = LdType.Label.copy(fontSize = 9.sp, letterSpacing = 1.1.sp))
            Spacer(Modifier.width(8.dp))
            Slider(
                value = exposure,
                onValueChange = onExposure,
                valueRange = 0.55f..1.9f,
                modifier = Modifier.weight(1f).height(36.dp),
                colors = SliderDefaults.colors(
                    thumbColor = LdColors.Rose,
                    activeTrackColor = LdColors.Rose,
                    inactiveTrackColor = Color(0x26FFFFFF),
                    activeTickColor = Color.Transparent,
                    inactiveTickColor = Color.Transparent
                )
            )
            Spacer(Modifier.width(4.dp))
            Text(
                String.format(Locale.US, "%.2f×", exposure),
                style = LdType.Micro,
                color = LdColors.TextPrimary,
                textAlign = TextAlign.End,
                modifier = Modifier.width(40.dp)
            )
        }
    }
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------

@Composable
fun GradientButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    icon: LdIcon? = null,
    subtitle: String? = null,
    enabled: Boolean = true
) {
    val shape = RoundedCornerShape(16.dp)
    Box(
        modifier = modifier
            .alpha(if (enabled) 1f else 0.55f)
            .clip(shape)
            .background(Brush.horizontalGradient(listOf(LdColors.Amber, LdColors.AmberDeep, LdColors.Coral)))
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Center
        ) {
            if (icon != null) {
                LdIcon(icon, Color(0xFF1B1104), Modifier.size(19.dp), stroke = 2.1.dp)
                Spacer(Modifier.width(9.dp))
            }
            Column(
                horizontalAlignment = if (subtitle != null) Alignment.Start else Alignment.CenterHorizontally
            ) {
                Text(text, style = LdType.Button, maxLines = 1)
                if (subtitle != null) {
                    Text(
                        subtitle,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.SemiBold,
                        fontSize = 7.sp,
                        lineHeight = 9.sp,
                        letterSpacing = 0.1.sp,
                        color = Color(0xCC1B1104),
                        maxLines = 2
                    )
                }
            }
        }
    }
}

@Composable
fun RoundActionButton(
    icon: LdIcon,
    tint: Color,
    onClick: () -> Unit,
    description: String,
    modifier: Modifier = Modifier,
    size: Int = 52,
    enabled: Boolean = true
) {
    val shape = RoundedCornerShape(16.dp)
    Box(
        modifier = modifier
            .size(size.dp)
            .alpha(if (enabled) 1f else 0.5f)
            .clip(shape)
            .background(LdColors.Panel)
            .border(1.dp, LdColors.Stroke, shape)
            .clickable(enabled = enabled, onClick = onClick)
            .semantics { contentDescription = description },
        contentAlignment = Alignment.Center
    ) {
        LdIcon(icon, tint, Modifier.size((size * 0.44f).dp))
    }
}

/** Small transient message pill shown above the bottom action bar. */
@Composable
fun SnackbarPill(message: String, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(50)
    Row(
        modifier = modifier
            .clip(shape)
            .background(Color(0xF20B111C))
            .border(1.dp, LdColors.StrokeStrong, shape)
            .padding(horizontal = 14.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(Modifier.size(6.dp).clip(CircleShape).background(LdColors.Amber))
        Spacer(Modifier.width(8.dp))
        Text(
            message,
            style = LdType.Body.copy(fontWeight = FontWeight.SemiBold),
            color = LdColors.TextPrimary,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis
        )
    }
}

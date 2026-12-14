package com.manojanasuri16.retrosync

import android.content.Context
import android.provider.Settings
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.scale
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** One spring for everything touchable: critically damped, medium stiffness, interruptible. */
fun <T> fluid() = spring<T>(dampingRatio = 1f, stiffness = Spring.StiffnessMedium)
/** Slight bounce, only for things released from a drag/flick. */
fun <T> release() = spring<T>(dampingRatio = 0.8f, stiffness = Spring.StiffnessMedium)

@Composable
fun reducedMotion(): Boolean {
    val ctx = LocalContext.current
    return remember { Settings.Global.getFloat(ctx.contentResolver, Settings.Global.ANIMATOR_DURATION_SCALE, 1f) == 0f }
}

/** RetroSync 1.1 palette, the same as the Nokia app (native-app/symbian/inc/rstheme.h). */
object Rs {
    val Bg = Color(0xFF101214)
    val Card = Color(0xFF1A1D21)
    val Raised = Color(0xFF23272C)
    val Border = Color(0xFF3A3F46)
    val Ink = Color(0xFFF2F2EE)
    val Muted = Color(0xFFA3A8AE)
    val Accent = Color(0xFF22C3EE)
    val OnAccent = Color(0xFF00161D)
    val AccentTint = Color(0xFF12262D)
    val Green = Color(0xFF5BD38A)
    val GreenTint = Color(0xFF1E2A20)
    val Violet = Color(0xFFB39DFF)
    val VioletTint = Color(0xFF221D33)
    val Warn = Color(0xFFF0A23A)
    val Red = Color(0xFFFF8A7A)
    val RedTint = Color(0xFF3A2220)
}

private val DarkScheme = darkColorScheme(
    primary = Rs.Accent, onPrimary = Rs.OnAccent, primaryContainer = Rs.AccentTint, onPrimaryContainer = Rs.Accent,
    secondary = Rs.Muted, secondaryContainer = Rs.Raised, onSecondaryContainer = Rs.Ink,
    tertiary = Rs.Green, background = Rs.Bg, onBackground = Rs.Ink, surface = Rs.Bg, onSurface = Rs.Ink,
    surfaceVariant = Rs.Raised, onSurfaceVariant = Rs.Muted, surfaceContainer = Rs.Card,
    surfaceContainerLow = Rs.Card, surfaceContainerHigh = Rs.Raised, surfaceContainerHighest = Rs.Raised,
    outline = Rs.Border, outlineVariant = Rs.Border,
    error = Rs.Red, onError = Rs.OnAccent, errorContainer = Rs.RedTint, onErrorContainer = Rs.Red)
private val LightScheme = lightColorScheme(
    primary = Color(0xFF00677F), onPrimary = Color.White, primaryContainer = Color(0xFFB8EAFF), onPrimaryContainer = Color(0xFF001F28),
    secondaryContainer = Color(0xFFE9E6E1), onSecondaryContainer = Color(0xFF1D1B18),
    background = Color(0xFFF7F5F2), surface = Color(0xFFF7F5F2), surfaceContainer = Color.White,
    surfaceContainerHigh = Color(0xFFEFECE8), onSurfaceVariant = Color(0xFF5E5A55), outline = Color(0xFFD0CBC4))

// System font; tight tracking and leading on large titles, ~0 on body, weight for hierarchy.
private val Type = Typography(
    headlineLarge = TextStyle(fontSize = 34.sp, lineHeight = 38.sp, letterSpacing = (-0.8).sp, fontWeight = FontWeight.Bold),
    headlineMedium = TextStyle(fontSize = 26.sp, lineHeight = 30.sp, letterSpacing = (-0.5).sp, fontWeight = FontWeight.Bold),
    titleLarge = TextStyle(fontSize = 22.sp, lineHeight = 26.sp, letterSpacing = (-0.3).sp, fontWeight = FontWeight.SemiBold),
    titleMedium = TextStyle(fontSize = 16.sp, lineHeight = 22.sp, letterSpacing = 0.sp, fontWeight = FontWeight.SemiBold),
    bodyLarge = TextStyle(fontSize = 16.sp, lineHeight = 22.sp, letterSpacing = 0.sp),
    bodyMedium = TextStyle(fontSize = 14.sp, lineHeight = 20.sp, letterSpacing = 0.sp),
    labelLarge = TextStyle(fontSize = 14.sp, lineHeight = 18.sp, letterSpacing = 0.sp, fontWeight = FontWeight.Medium),
    labelMedium = TextStyle(fontSize = 12.sp, lineHeight = 16.sp, letterSpacing = 0.2.sp, fontWeight = FontWeight.Medium),
)

@Composable
fun RetroTheme(content: @Composable () -> Unit) {
    // the RetroSync palette everywhere (no wallpaper colours), so both apps look alike
    val scheme: ColorScheme = if (isSystemInDarkTheme()) DarkScheme else LightScheme
    MaterialTheme(colorScheme = scheme, typography = Type, content = content)
}

/** Reacts on touch-down (not release) with a spring scale; always interruptible. */
@Composable
fun Modifier.pressable(enabled: Boolean = true, label: String? = null, onClick: () -> Unit): Modifier {
    var pressed by remember { mutableStateOf(false) }
    val s by animateFloatAsState(if (pressed) 0.96f else 1f, fluid(), label = "press")
    return this.scale(s)
        .semantics(mergeDescendants = true) { role = Role.Button; onClick(label) { onClick(); true } }
        .pointerInput(enabled) {
            if (enabled) detectTapGestures(onPress = { pressed = true; try { tryAwaitRelease() } finally { pressed = false } }, onTap = { onClick() })
        }
}

@Composable
fun Pill(text: String, color: Color, onColor: Color, modifier: Modifier = Modifier, onClick: () -> Unit) {
    val c by animateColorAsState(color, fluid(), label = "pill")
    Box(
        modifier.pressable(onClick = onClick).background(c, RoundedCornerShape(50)).padding(horizontal = 20.dp, vertical = 12.dp),
    ) { androidx.compose.material3.Text(text, color = onColor, style = MaterialTheme.typography.labelLarge) }
}

fun Context.dp(v: Int) = (v * resources.displayMetrics.density).toInt()

/** Small rounded label, e.g. the kind of a network address. */
@Composable
fun Chip(text: String, bg: Color, fg: Color, modifier: Modifier = Modifier) {
    Box(modifier.background(bg, RoundedCornerShape(50)).padding(horizontal = 10.dp, vertical = 3.dp)) {
        androidx.compose.material3.Text(text, color = fg, style = MaterialTheme.typography.labelMedium)
    }
}

/** A coloured dot in front of a status line. */
@Composable
fun Dot(color: Color, modifier: Modifier = Modifier) {
    Box(modifier.size(8.dp).background(color, androidx.compose.foundation.shape.CircleShape))
}

/** A folder's direction, as on the Nokia: ⇅ two-way (cyan), ↑ phones upload (green), ↓ phones download (violet). */
@Composable
fun ModeIcon(mode: String, modifier: Modifier = Modifier) {
    val (glyph, fg, bg) = when (mode) {
        "sendonly" -> Triple("\u2191", Rs.Green, Rs.GreenTint)
        "receiveonly" -> Triple("\u2193", Rs.Violet, Rs.VioletTint)
        else -> Triple("\u21C5", Rs.Accent, Rs.AccentTint)
    }
    Box(modifier.size(40.dp).background(bg, RoundedCornerShape(12.dp)), contentAlignment = androidx.compose.ui.Alignment.Center) {
        androidx.compose.material3.Text(glyph, color = fg, style = MaterialTheme.typography.titleLarge)
    }
}

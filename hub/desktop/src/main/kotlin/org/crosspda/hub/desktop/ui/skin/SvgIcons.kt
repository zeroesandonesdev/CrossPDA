package org.crosspda.hub.desktop.ui.skin

import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.toComposeImageBitmap
import org.jetbrains.skia.Data
import org.jetbrains.skia.Rect
import org.jetbrains.skia.Surface
import org.jetbrains.skia.svg.SVGDOM
import org.jetbrains.skia.svg.SVGLength
import org.jetbrains.skia.svg.SVGLengthUnit
import java.io.ByteArrayInputStream
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit
import java.util.concurrent.TimeoutException
import javax.xml.stream.XMLInputFactory
import javax.xml.stream.XMLStreamConstants

// A skin's SVG icons are checked and drawn once, on the skin worker, into a
// small bitmap per icon. Rows then draw the bitmap: no SVG work in composition.

/** Most elements in one icon SVG. */
const val SVG_ELEMENT_LIMIT = 2000

/** Deepest element nesting in one icon SVG. */
const val SVG_DEPTH_LIMIT = 32

/** Most `<use>` elements in one icon SVG: each copies a subtree, so nested ones multiply. */
const val SVG_USE_LIMIT = 8

/** Largest width, height or viewBox side an icon SVG may give. */
const val SVG_SIZE_LIMIT = 4096f

/** Longest one icon may take to draw. */
const val SVG_DRAW_MS = 500L

/** Side of the bitmap each icon is drawn into; drawn smaller on screen. */
const val ICON_PIXELS = 72

/** Elements that would load other files, hide CSS (`<style>`), or are too costly for an icon. */
private val REFUSED = setOf("image", "foreignObject", "script", "filter", "feImage", "pattern", "style")

/** Why [bytes] isn't accepted as an icon, or null if it is. Reads no other files and no DTD. */
fun svgProblem(bytes: ByteArray): String? {
    val factory = XMLInputFactory.newFactory().apply {
        setProperty(XMLInputFactory.SUPPORT_DTD, false)
        setProperty(XMLInputFactory.IS_SUPPORTING_EXTERNAL_ENTITIES, false)
    }
    try {
        val r = factory.createXMLStreamReader(ByteArrayInputStream(bytes))
        var depth = 0
        var elements = 0
        var uses = 0
        var root = true
        while (r.hasNext()) {
            when (r.next()) {
                XMLStreamConstants.DTD -> return "has a DOCTYPE"
                XMLStreamConstants.START_ELEMENT -> {
                    val name = r.localName
                    if (++elements > SVG_ELEMENT_LIMIT) return "has more than $SVG_ELEMENT_LIMIT elements"
                    if (++depth > SVG_DEPTH_LIMIT) return "is nested more than $SVG_DEPTH_LIMIT deep"
                    if (name in REFUSED) return "uses <$name>"
                    if (name == "use" && ++uses > SVG_USE_LIMIT) return "has more than $SVG_USE_LIMIT <use> elements"
                    for (i in 0 until r.attributeCount) {
                        val attr = r.getAttributeLocalName(i)
                        val value = r.getAttributeValue(i).trim()
                        if (attr == "href" && !value.startsWith("#")) return "links to another file"
                        if (!urlsAreLocal(value)) return "links to another file"
                    }
                    if (root) {
                        root = false
                        if (name != "svg") return "is not an SVG"
                        sizeProblem(r.getAttributeValue(null, "width"), r.getAttributeValue(null, "height"), r.getAttributeValue(null, "viewBox"))?.let { return it }
                    }
                }
                XMLStreamConstants.END_ELEMENT -> depth--
            }
        }
        r.close()
        return if (root) "is empty" else null
    } catch (e: Exception) {
        return "is not valid XML"
    }
}

private val URL = Regex("""url\s*\(\s*(['"]?)\s*([^)]*?)\s*\1\s*\)""", RegexOption.IGNORE_CASE)

/** True if every `url(...)` in [value] points into this file (`#id`); a `url(` that doesn't parse counts as not local. */
internal fun urlsAreLocal(value: String): Boolean {
    val all = Regex("""url\s*\(""", RegexOption.IGNORE_CASE).findAll(value).count()
    val parsed = URL.findAll(value).toList()
    return parsed.size == all && parsed.all { it.groupValues[2].startsWith("#") }
}

private fun sizeProblem(width: String?, height: String?, viewBox: String?): String? {
    for (v in listOfNotNull(width, height)) {
        val n = v.trim().removeSuffix("px").toFloatOrNull() ?: continue // a percentage or unit: drawn to fit
        if (n <= 0 || n > SVG_SIZE_LIMIT) return "is larger than ${SVG_SIZE_LIMIT.toInt()} units"
    }
    viewBox?.let { vb ->
        val p = vb.trim().split(Regex("[\\s,]+")).mapNotNull { it.toFloatOrNull() }
        if (p.size != 4 || p[2] <= 0 || p[3] <= 0 || p[2] > SVG_SIZE_LIMIT || p[3] > SVG_SIZE_LIMIT) return "has a bad viewBox"
    }
    return null
}

/**
 * Draws a checked SVG into an [ICON_PIXELS] square bitmap, or throws. The
 * drawing runs on its own thread so a slow file can be given up after
 * [SVG_DRAW_MS]; Skia can't be interrupted, so that thread is left to finish.
 */
fun drawSvgIcon(bytes: ByteArray, timeoutMs: Long = SVG_DRAW_MS): ImageBitmap {
    val task = FutureTask {
        val dom = SVGDOM(Data.makeFromBytes(bytes))
        val root = dom.root ?: error("no root")
        if (root.viewBox == null) {
            val size = root.getIntrinsicSize(org.jetbrains.skia.svg.SVGLengthContext(ICON_PIXELS.toFloat(), ICON_PIXELS.toFloat()))
            if (size.x > 0 && size.y > 0) root.viewBox = Rect.makeWH(size.x, size.y)
        }
        // Fit the picture to the bitmap whatever width and height the file gives.
        root.width = SVGLength(100f, SVGLengthUnit.PERCENTAGE)
        root.height = SVGLength(100f, SVGLengthUnit.PERCENTAGE)
        dom.setContainerSize(ICON_PIXELS.toFloat(), ICON_PIXELS.toFloat())
        val surface = Surface.makeRasterN32Premul(ICON_PIXELS, ICON_PIXELS)
        dom.render(surface.canvas)
        surface.makeImageSnapshot().toComposeImageBitmap()
    }
    Thread(task, "hub-skin-svg").apply { isDaemon = true }.start()
    try {
        return task.get(timeoutMs, TimeUnit.MILLISECONDS)
    } catch (e: TimeoutException) {
        task.cancel(true)
        throw e
    }
}

"""Compile post-processing user-effect shaders offscreen, outside MoBu.

A user effect that fails to compile stops Sergei's whole post chain until
"Reload Shaders" is pressed, so check here first.
Usage: python glsl_check.py file.glslf [...]
"""
import sys
from PySide6.QtGui import QGuiApplication, QOffscreenSurface, QOpenGLContext, QSurfaceFormat
from PySide6.QtOpenGL import QOpenGLShader, QOpenGLShaderProgram

VERT = """#version 140
in vec4 position; out vec2 texCoord;
void main() { texCoord = position.zw; gl_Position = vec4(position.xy, 0.0, 1.0); }
"""

app = QGuiApplication(sys.argv[:1])
fmt = QSurfaceFormat()
fmt.setVersion(3, 3)
fmt.setProfile(QSurfaceFormat.CompatibilityProfile)
ctx = QOpenGLContext()
ctx.setFormat(fmt)
assert ctx.create(), "no GL context"
surf = QOffscreenSurface()
surf.setFormat(ctx.format())
surf.create()
ctx.makeCurrent(surf)

ok = True
for path in sys.argv[1:]:
    prog = QOpenGLShaderProgram()
    prog.addShaderFromSourceCode(QOpenGLShader.Vertex, VERT)
    # Qt only recognises #version on the first line; MoBu accepts comments before it.
    lines = open(path, encoding="utf-8").read().splitlines()
    lines.sort(key=lambda l: not l.lstrip().startswith("#version"))
    good = prog.addShaderFromSourceCode(QOpenGLShader.Fragment, "\n".join(lines)) and prog.link()
    print(("OK   " if good else "FAIL ") + path)
    if not good:
        print(prog.log())
    ok &= good
sys.exit(0 if ok else 1)

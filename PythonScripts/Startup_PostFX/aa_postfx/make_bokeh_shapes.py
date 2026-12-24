"""Write the default bokeh shape images (white aperture on black) into PostFX/bokeh.

Usage: python make_bokeh_shapes.py
"""
import math
import os
import sys

from PySide6.QtCore import QPointF, Qt
from PySide6.QtGui import QBrush, QColor, QGuiApplication, QImage, QPainter, QPainterPath, QPen, QPolygonF

SIZE = 256
RADIUS = 0.46 * SIZE      # leave a margin so the edge is never cut by the texture border
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "bokeh")


def aperture(pBlades, pRotation=-90.0):
    lPath = QPainterPath()
    c = SIZE / 2.0
    if pBlades == 0:
        lPath.addEllipse(QPointF(c, c), RADIUS, RADIUS)
        return lPath
    lPoints = [QPointF(c + RADIUS * math.cos(math.radians(pRotation + 360.0 * i / pBlades)),
                       c + RADIUS * math.sin(math.radians(pRotation + 360.0 * i / pBlades)))
               for i in range(pBlades)]
    lPath.addPolygon(QPolygonF(lPoints))
    lPath.closeSubpath()
    return lPath


def write(pName, pBlades):
    img = QImage(SIZE, SIZE, QImage.Format_RGB32)
    img.fill(Qt.black)
    p = QPainter(img)
    p.setRenderHint(QPainter.Antialiasing)
    lPath = aperture(pBlades)
    p.fillPath(lPath, QBrush(QColor(205, 205, 205)))
    p.setPen(QPen(QColor(255, 255, 255), SIZE * 0.03))   # brighter rim, like real lens bokeh
    p.drawPath(lPath)
    p.end()
    lFile = os.path.join(OUT_DIR, pName)
    img.save(lFile)
    print("wrote", lFile)


if __name__ == "__main__":
    app = QGuiApplication(sys.argv[:1])
    os.makedirs(OUT_DIR, exist_ok=True)
    write("bokeh_circle.png", 0)
    write("bokeh_pentagon.png", 5)
    write("bokeh_hexagon.png", 6)
    write("bokeh_octagon.png", 8)

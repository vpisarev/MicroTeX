#include "graphic_qt.h"

#include "config.h"

#if defined(BUILD_QT) && !defined(MEM_CHECK)

#include "platform/qt/graphic_qt.h"

#include <QDebug>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QtMath>
#include <QFile>
#include <QGlyphRun>
#include <QPainterPath>
#include <QRawFont>

using namespace tex;
using namespace std;

QMap<QString, QString> Font_qt::_loaded_families;

// The engine creates fonts of size ~1 and expects the canvas to be scaled
// already. Qt cannot do that: FreeType refuses to render a 1-pixel QFont,
// prints "render glyph failed err=62", and Qt then dereferences the null
// bitmap and crashes the process. The QFont is therefore always kept at
// kBasePx pixels and the requested size is obtained by scaling the canvas.
static constexpr int kBasePx = 64;

// The engine loads its cmr10/cmsy10/cmmi10 through addApplicationFont and
// then asks for them BY FAMILY NAME. If the system happens to have a font
// with the same name -- the LyX package ships
// /usr/share/fonts/truetype/lyx/cmsy10.ttf, for instance -- Qt hands back
// the system one. That font uses a different encoding, so \otimes (slot
// U+00AB in cmsy10) came out as a left guillemet. Reading the file straight
// into a QRawFont keeps family matching out of the picture entirely.
static QMap<QString, QByteArray>& fontDataCache() {
  static QMap<QString, QByteArray> cache;
  return cache;
}

namespace tex {
// Some wstrings arrive with a \0 at end, so we remove when converting
QString wstring_to_QString(const std::wstring& ws)
{
  QString out = QString::fromStdWString(ws);
  auto index = out.indexOf(QChar('\0'));
  if (index != -1)
    out.truncate(index);
  return out;
}
}

Font_qt::Font_qt(const string& family, int style, float size) {

//  qInfo() << "new font" << QString::fromStdString(family) << style << size;

  _font.setFamily(QString::fromStdString(family));
  _size = size;
  _font.setPixelSize(kBasePx);  // see the comment on kBasePx

  _font.setBold(style & BOLD);
  _font.setItalic(style & ITALIC);
}

Font_qt::Font_qt(const string& file, float size)
{
//  qInfo() << "new font" << QString::fromStdString(file) << size;

  // set size for newly loaded and previously loaded font
  _size = size;
  _font.setPixelSize(kBasePx);  // see the comment on kBasePx

  QString filename(QString::fromStdString(file));
  if(!QFile::exists(filename)) {
      filename.prepend(":/");
//      qInfo() << "new filename" << filename;
  }

  {  // read the file ourselves, see the comment on fontDataCache
    if (!fontDataCache().contains(filename)) {
      QFile f(filename);
      fontDataCache()[filename] = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    const QByteArray& data = fontDataCache()[filename];
    if (!data.isEmpty()) _raw = QRawFont(data, kBasePx, QFont::PreferDefaultHinting);
  }

  if(_loaded_families.contains(filename)) {
    // file already loaded
    _font.setFamily(_loaded_families.value(filename));
#ifdef HAVE_LOG
    __log << file << " already loaded, skip\n";
#endif
    return;
  }

  QFontDatabase db;
  int id = db.addApplicationFont(filename);
  if( id == -1 ) {
#ifdef HAVE_LOG
    __log << file << " failed to load\n";
#endif
  } else {
    QStringList families = db.applicationFontFamilies(id);
    if( families.size() > 0 ) {
      _loaded_families[filename] = families.first();
      _font.setFamily(families.first());
    } else {
#ifdef HAVE_LOG
    __log << file << " no font families found\n";
#endif
    }
  }
}

string Font_qt::getFamily() const {
  return _font.family().toStdString();
}

int Font_qt::getStyle() const {
  int out = PLAIN;
  if(_font.bold())   out |= BOLD;
  if(_font.italic()) out |= ITALIC;
  return out;
}

QFont Font_qt::getQFont() const {
  return _font;
}

float Font_qt::getSize() const {
  return _size;  // not pointSizeF(): it is no longer set
}

float Font_qt::renderScale() const {
  return _size / static_cast<float>(kBasePx);
}

sptr<Font> Font_qt::deriveFont(int style) const {
  return sptrOf<Font_qt>(getFamily(), style, getSize());
}

bool Font_qt::operator==(const Font& ft) const {
  const Font_qt& o = static_cast<const Font_qt&>(ft);

  return getFamily()==o.getFamily() && getSize()==o.getSize() &&
    getStyle()==o.getStyle();
}

bool Font_qt::operator!=(const Font& ft) const {
  return !(*this == ft);
}

Font* Font::create(const string& file, float size) {
  return new Font_qt(file, size);
}

sptr<Font> Font::_create(const string& name, int style, float size) {
  return sptrOf<Font_qt>(name, style, size);
}

/**************************************************************************************************/

TextLayout_qt::TextLayout_qt(const std::wstring& src, const sptr<Font_qt>& f) :
  _font(f->getQFont()),
  _text(wstring_to_QString(src)),
  _scale(f->renderScale())
{
}

void TextLayout_qt::getBounds(Rect& r) {
  QFontMetricsF fm(_font);
  QRectF br(fm.boundingRect(_text));

  // metrics come from the large font, bring them to the requested size
  r.x = br.left() * _scale;
  r.y = br.top() * _scale;
  r.w = br.width() * _scale;
  r.h = br.height() * _scale;
}

void TextLayout_qt::draw(Graphics2D& g2, float x, float y) {
  Graphics2D_qt& g = static_cast<Graphics2D_qt&>(g2);
  QPainter* p = g.getQPainter();
  // draw with the large font in a scaled-down coordinate system
  p->save();
  p->setFont(_font);
  p->translate(x, y);
  p->scale(_scale, _scale);
  p->drawText(QPointF(0, 0), _text);
  p->restore();
}

sptr<TextLayout> TextLayout::create(const std::wstring& src, const sptr<Font>& font) {
  sptr<Font_qt> f = static_pointer_cast<Font_qt>(font);
  return sptrOf<TextLayout_qt>(src, f);
}

/**************************************************************************************************/

//Font_qt Graphics2D_qt::_default_font("SansSerif", PLAIN, 20.f);

Graphics2D_qt::Graphics2D_qt(QPainter* painter)
    : _painter(painter) {
  _sx = _sy = 1.f;
  setColor(BLACK);
  setStroke(Stroke());
  setFont(&_default_font);
}

QPainter* Graphics2D_qt::getQPainter() const {
  return _painter;
}

QBrush Graphics2D_qt::getQBrush() const {
  return QBrush(QColor(color_r(_color), color_g(_color),
                       color_b(_color), color_a(_color)));
}

void Graphics2D_qt::setPen() {

  QBrush brush(getQBrush());

  Qt::PenCapStyle cap;
  switch (_stroke.cap) {
  case CAP_ROUND:
    cap = Qt::RoundCap;
    break;
  case CAP_SQUARE:
    cap = Qt::SquareCap;
    break;
  case CAP_BUTT:
  default:
    cap = Qt::FlatCap;
    break;
  }

  Qt::PenJoinStyle join;
  switch (_stroke.join) {
  case JOIN_BEVEL:
    join = Qt::BevelJoin;
    break;
  case JOIN_ROUND:
    join = Qt::RoundJoin;
    break;
  case JOIN_MITER:
  default:
    join = Qt::MiterJoin;
    break;
  }

  QPen pen(brush, _stroke.lineWidth, Qt::SolidLine, cap, join);
  pen.setMiterLimit(_stroke.miterLimit);
  _painter->setPen(pen);
}

void Graphics2D_qt::setColor(color c) {
  _color = c;
  setPen();
}

color Graphics2D_qt::getColor() const {
  return _color;
}

void Graphics2D_qt::setStroke(const Stroke& s) {
  _stroke = s;
  setPen();
}

const Stroke& Graphics2D_qt::getStroke() const {
  return _stroke;
}

void Graphics2D_qt::setStrokeWidth(float w) {
  _stroke.lineWidth = w;
  setPen();
}

const Font* Graphics2D_qt::getFont() const {
  return _font;
}

void Graphics2D_qt::setFont(const Font* font) {
  _font = static_cast<const Font_qt*>(font);
}

void Graphics2D_qt::translate(float dx, float dy) {
  //qInfo() << "translate" << dx << dy;
  _painter->translate(dx, dy);
}

void Graphics2D_qt::scale(float sx, float sy) {
  //qInfo() << "scale" << sx << sy;
  _sx *= sx;
  _sy *= sy;
  _painter->scale(sx, sy);
}

void Graphics2D_qt::rotate(float angle) {
  //qInfo() << "rotate" << angle;
  _painter->rotate(qRadiansToDegrees(angle));
}

void Graphics2D_qt::rotate(float angle, float px, float py) {

  //qInfo() << "translate" << px << py << "rotate" << angle;
  _painter->translate(px, py);
  _painter->rotate(qRadiansToDegrees(angle));
  _painter->translate(-px, -py);
}

void Graphics2D_qt::reset() {
  _painter->setTransform(QTransform());
  _sx = _sy = 1.f;
}

float Graphics2D_qt::sx() const {
  return _sx;
}

float Graphics2D_qt::sy() const {
  return _sy;
}

void Graphics2D_qt::drawChar(wchar_t c, float x, float y) {
  std::wstring str = {c};
  drawText(str, x, y);
}

void Graphics2D_qt::drawText(const std::wstring& t, float x, float y) {

  QString text = wstring_to_QString(t);
  //qInfo() << "text" << x << y << text << text.toLocal8Bit();
  //for(size_t i=0; i<t.size(); ++i)
  //  qInfo() << 'v' << int(t[i]);

  // large font + scaled-down canvas, see kBasePx
  const float k = _font->renderScale();
  const QFont qf = _font->getQFont();
  _painter->save();
  _painter->translate(x, y);
  _painter->scale(k, k);

  // Draw by GLYPH INDEX rather than by character code. The engine works in
  // TeX font encodings: \otimes is slot U+00AB of cmsy10, which holds the
  // tensor sign. Plain drawText hands the string to Qt's text pipeline,
  // which substitutes a system font for U+00AB (a guillemet was drawn), and
  // with NoFontMerging it yields .notdef instead. QRawFont goes straight to
  // the font's own Unicode table and performs no substitution.
  // Prefer the file-loaded font; QRawFont::fromFont would go through family
  // matching again and hand back the system font.
  QRawFont raw = _font->rawFont();
  if (!raw.isValid()) raw = QRawFont::fromFont(qf);
  QList<quint32> idx;
  if (raw.isValid()) idx = raw.glyphIndexesForString(text);
  bool byGlyph = raw.isValid() && !idx.isEmpty();
  for (quint32 g : idx) {
    if (g == 0) { byGlyph = false; break; }  // .notdef
  }
  if (byGlyph) {
    // Fill the glyph OUTLINES. A QGlyphRun over a file-loaded QRawFont draws
    // nothing on Qt 6.10, while pathForGlyph works and additionally makes the
    // result independent of the rasteriser and of hinting.
    const QList<QPointF> adv = raw.advancesForGlyphIndexes(idx);
    QPointF cur(0, 0);
    _painter->setPen(Qt::NoPen);
    _painter->setBrush(getQBrush());
    for (int i = 0; i < idx.size(); ++i) {
      QPainterPath path = raw.pathForGlyph(idx[i]);
      if (!path.isEmpty()) {
        path.translate(cur);
        _painter->drawPath(path);
      }
      if (i < adv.size()) cur += adv[i];
    }
  } else {
    _painter->setFont(qf);
    _painter->drawText(QPointF(0, 0), text);
  }
  _painter->restore();
}

void Graphics2D_qt::drawLine(float x1, float y1, float x2, float y2) {
  _painter->drawLine(QPointF(x1, y1), QPointF(x2, y2));
}

void Graphics2D_qt::drawRect(float x, float y, float w, float h) {
  _painter->drawRect(QRectF(x, y, w, h));
}

void Graphics2D_qt::fillRect(float x, float y, float w, float h) {
  _painter->fillRect(QRectF(x, y, w, h), getQBrush());
}

void Graphics2D_qt::drawRoundRect(float x, float y, float w, float h, float rx, float ry) {
  _painter->drawRoundedRect(QRectF(x, y, w, h), rx, ry);
}

void Graphics2D_qt::fillRoundRect(float x, float y, float w, float h, float rx, float ry) {
  _painter->setPen(QPen(Qt::NoPen));
  _painter->setBrush(getQBrush());

  _painter->drawRoundedRect(QRectF(x, y, w, h), rx, ry);

  setPen();
  _painter->setBrush(QBrush());
}


/**************************************************************************************************/


#endif

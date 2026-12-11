using System; using System.IO; using System.Linq; using System.Text; using System.Drawing; using System.Drawing.Imaging;
using System.Globalization; using System.Runtime.InteropServices;
public static class Ana {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  public static float[,] Gray(string path) {
    using (var bmp = new Bitmap(path)) {
      int w = bmp.Width, h = bmp.Height; var g = new float[h, w];
      var d = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
      var buf = new byte[d.Stride * h]; Marshal.Copy(d.Scan0, buf, 0, buf.Length); bmp.UnlockBits(d);
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int o = y * d.Stride + x * 3; g[y, x] = 0.114f * buf[o] + 0.587f * buf[o + 1] + 0.299f * buf[o + 2]; }
      return g; } }
  static string[] Files(string dir) { return Directory.GetFiles(dir, "*.jpg").OrderBy(f => f).ToArray(); }
  static string T(string f) { return Path.GetFileNameWithoutExtension(f).Split('_').Last().Replace(',', '.'); }
  // Diferencia entre cuadros: arriba (cámara/mundo) y abajo (arma), y brillo central (fogonazo).
  public static string Diff(string dir) {
    var sb = new StringBuilder(); float[,] prev = null;
    foreach (var f in Files(dir)) { var g = Gray(f); int H = g.GetLength(0), W = g.GetLength(1); double top = 0, bot = 0, br = 0; int nt = 0, nb = 0, nbr = 0;
      for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        if (prev != null) { double d = Math.Abs(g[y, x] - prev[y, x]); if (y < H * 0.45) { top += d; nt++; } else { bot += d; nb++; } }
        if (y > H * 0.25 && y < H * 0.6 && x > W * 0.35 && x < W * 0.65) { br += g[y, x]; nbr++; } }
      sb.AppendLine(string.Format(CI, "{0} {1:F2} {2:F2} {3:F1}", T(f), nt > 0 ? top / nt : 0, nb > 0 ? bot / nb : 0, br / nbr)); prev = g; }
    return sb.ToString(); }
  static double Sad(float[,] a, float[,] b, int x, int y, int w, int h, int dx, int dy) {
    int H = b.GetLength(0), W = b.GetLength(1); double s = 0;
    for (int j = 0; j < h; j++) { int yy = y + j + dy; if (yy < 0 || yy >= H) return 1e30;
      for (int i = 0; i < w; i++) { int xx = x + i + dx; if (xx < 0 || xx >= W) return 1e30; s += Math.Abs(a[y + j, x + i] - b[yy, xx]); } }
    return s / (w * h); }
  public static string Match(float[,] a, float[,] b, int x, int y, int w, int h, int R) {
    var c = new double[2 * R + 1, 2 * R + 1]; double best = 1e30; int bx = 0, by = 0;
    for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { double s = Sad(a, b, x, y, w, h, dx, dy); c[dy + R, dx + R] = s; if (s < best) { best = s; bx = dx; by = dy; } }
    double fx = bx, fy = by;
    if (bx > -R && bx < R) { double l = c[by + R, bx + R - 1], m = c[by + R, bx + R], r = c[by + R, bx + R + 1]; double den = l - 2 * m + r; if (den > 1e-9) fx += 0.5 * (l - r) / den; }
    if (by > -R && by < R) { double u = c[by + R - 1, bx + R], m = c[by + R, bx + R], d = c[by + R + 1, bx + R]; double den = u - 2 * m + d; if (den > 1e-9) fy += 0.5 * (u - d) / den; }
    return string.Format(CI, "{0:F2} {1:F2} {2:F1}", fx, fy, best); }
  // patches: "name:x,y,w,h;..." ; refIdx < 0 => compara contra el cuadro anterior (acumula)
  public static string Track(string dir, string patches, int refIdx, int R, int from, int to) {
    var fs = Files(dir); var ps = patches.Split(';').Select(p => { var a = p.Split(':'); return Tuple.Create(a[0], a[1].Split(',').Select(int.Parse).ToArray()); }).ToArray();
    var refG = Gray(fs[Math.Max(refIdx, 0)]); var sb = new StringBuilder();
    for (int i = Math.Max(from, 0); i < Math.Min(fs.Length, to + 1); i++) { var g = Gray(fs[i]); sb.Append(i).Append(' ').Append(T(fs[i]));
      foreach (var p in ps) sb.Append(' ').Append(p.Item1).Append(' ').Append(Match(refG, g, p.Item2[0], p.Item2[1], p.Item2[2], p.Item2[3], R));
      sb.AppendLine(); }
    return sb.ToString(); }
  // Recorta una región de varios cuadros (from..to cada step) en una tira, ampliada.
  public static void Strip(string dir, string outPath, int from, int to, int step, int x, int y, int w, int h, int cols, int scale) {
    var fs = Files(dir); var idx = Enumerable.Range(from, to - from + 1).Where(i => (i - from) % step == 0 && i < fs.Length).ToArray();
    int rows = (idx.Length + cols - 1) / cols; using (var o = new Bitmap(cols * w * scale, rows * h * scale)) using (var gr = Graphics.FromImage(o)) {
      gr.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.NearestNeighbor; var font = new Font("Arial", 10);
      for (int k = 0; k < idx.Length; k++) using (var b = new Bitmap(fs[idx[k]])) { int ox = (k % cols) * w * scale, oy = (k / cols) * h * scale;
        gr.DrawImage(b, new Rectangle(ox, oy, w * scale, h * scale), new Rectangle(x, y, w, h), GraphicsUnit.Pixel);
        gr.FillRectangle(Brushes.Black, ox, oy, 70, 15); gr.DrawString(idx[k] + " " + T(fs[idx[k]]), font, Brushes.Yellow, ox + 1, oy); }
      o.Save(outPath, ImageFormat.Jpeg); } }
}
public static class Ammo {
  public static string Run(string dir, int x, int y, int w, int h) {
    var fs = System.IO.Directory.GetFiles(dir, "*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder(); float[,] prev = null;
    for (int k = 0; k < fs.Length; k++) { var g = Ana.Gray(fs[k]); double d = 0;
      if (prev != null) for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) d += Math.Abs(g[j, i] - prev[j, i]);
      sb.AppendLine(k + " " + Path.GetFileNameWithoutExtension(fs[k]).Split('_').Last().Replace(',', '.') + " " + (d / (w * h)).ToString("F2", CultureInfo.InvariantCulture)); prev = g; }
    return sb.ToString(); } }
public static class Ring {
  // Anillo de la mira trasera: diámetro exterior y centro, en px, por cuadro.
  public static string Run(string dir, int cx, int y0, int y1, int half, float thr) {
    var fs = System.IO.Directory.GetFiles(dir, "*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder(); var ci = CultureInfo.InvariantCulture;
    foreach (var f in fs) { var g = Ana.Gray(f); int top = -1; double best = 0; double bcx = 0; int by = 0;
      for (int y = y0; y < y1; y++) { int l = -1, r = -1, n = 0;
        for (int x = cx - half; x <= cx + half; x++) if (g[y, x] < thr) { if (l < 0) l = x; r = x; n++; }
        if (n < 3) { if (top >= 0 && y - top > 4) break; continue; }
        if (top < 0) top = y;
        double sp = r - l; if (sp > best) { best = sp; bcx = 0.5 * (l + r); by = y; }
        if (y - top > Math.Max(0.75 * best, 10)) break; }
      sb.AppendLine(string.Format(ci, "{0} {1:F1} {2:F1} {3} {4}", Path.GetFileNameWithoutExtension(f).Split('_').Last().Replace(',', '.'), best, bcx, top, by)); }
    return sb.ToString(); } }
// Sway al caminar: por cuadro, posición del arma (parches "gun" contra el cuadro de referencia) y velocidad del fondo
// (parches "bg" contra el cuadro anterior, en el mismo lugar de la pantalla). Salida: idx t nombre dx dy err ...
public static class Sway {
  public static string Run(string dir, string gunPatches, string bgPatches, int refIdx, int R, int Rbg) {
    var fs = System.IO.Directory.GetFiles(dir, "*.jpg").OrderBy(f => f).ToArray();
    Func<string, Tuple<string, int[]>[]> parse = s => s.Split(';').Select(p => { var a = p.Split(':'); return Tuple.Create(a[0], a[1].Split(',').Select(int.Parse).ToArray()); }).ToArray();
    var gp = parse(gunPatches); var bp = parse(bgPatches);
    var refG = Ana.Gray(fs[refIdx]); float[,] prev = null; var sb = new StringBuilder();
    for (int i = 0; i < fs.Length; i++) {
      var g = Ana.Gray(fs[i]);
      sb.Append(i).Append(' ').Append(Path.GetFileNameWithoutExtension(fs[i]).Split('_').Last().Replace(',', '.'));
      foreach (var p in gp) sb.Append(' ').Append(p.Item1).Append(' ').Append(Ana.Match(refG, g, p.Item2[0], p.Item2[1], p.Item2[2], p.Item2[3], R));
      foreach (var p in bp) sb.Append(' ').Append(p.Item1).Append(' ').Append(prev == null ? "0.00 0.00 0.0" : Ana.Match(prev, g, p.Item2[0], p.Item2[1], p.Item2[2], p.Item2[3], Rbg));
      sb.AppendLine(); prev = g; }
    return sb.ToString(); } }
// Cruz de cadera: distancia (px) del centro al borde interno de la raya más cercana a cada lado (izq, der, arriba,
// abajo). Raya = píxel al menos DT más claro que el fondo de alrededor (mediana de una ventana). -1 = no se vio.
public static class Cross {
  static int Edge(float[,] g, int cx, int cy, int dx, int dy, int from, int to, float dt) {
    for (int r = from; r <= to; r++) { int x = cx + dx * r, y = cy + dy * r;
      if (x < 2 || y < 2 || x >= g.GetLength(1) - 2 || y >= g.GetLength(0) - 2) return -1;
      // fondo: a los costados de la raya (perpendicular al rayo), a 4 px
      float bg = dx != 0 ? 0.5f * (g[y - 4, x] + g[y + 4, x]) : 0.5f * (g[y, x - 4] + g[y, x + 4]);
      if (g[y, x] - bg > dt && g[y, x] > 150) return r; }
    return -1; }
  public static string Run(string dir, int cx, int cy, int from, int to, float dt) {
    var fs = System.IO.Directory.GetFiles(dir, "*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder();
    foreach (var f in fs) { var g = Ana.Gray(f);
      sb.AppendLine(Path.GetFileNameWithoutExtension(f).Split('_').Last().Replace(',', '.') + " " + Edge(g, cx, cy, -1, 0, from, to, dt) + " " + Edge(g, cx, cy, 1, 0, from, to, dt)
        + " " + Edge(g, cx, cy, 0, -1, from, to, dt) + " " + Edge(g, cx, cy, 0, 1, from, to, dt)); }
    return sb.ToString(); } }
public static class Cross2 {
  // Igual que Cross, pero primero ubica el punto central (el píxel más claro respecto de su entorno en ±R px del centro).
  public static string Run(string dir, int cx0, int cy0, int R, int from, int to, float dt) {
    var fs = System.IO.Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder();
    var mi = typeof(Cross).GetMethod("Edge", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
    foreach (var f in fs) { var g = Ana.Gray(f); float best = -1e9f; int bx = cx0, by = cy0;
      for (int y = cy0 - R; y <= cy0 + R; y++) for (int x = cx0 - R; x <= cx0 + R; x++) {
        float ring = 0.25f * (g[y - 4, x] + g[y + 4, x] + g[y, x - 4] + g[y, x + 4]); float c = g[y, x] - ring; if (c > best) { best = c; bx = x; by = y; } }
      var e = new int[4]; int[,] d = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
      for (int k = 0; k < 4; k++) e[k] = (int)mi.Invoke(null, new object[] { g, bx, by, d[k, 0], d[k, 1], from, to, dt });
      sb.AppendLine(Path.GetFileNameWithoutExtension(f).Split('_').Last().Replace(',', '.') + " " + bx + " " + by + " " + best.ToString("F0") + " " + e[0] + " " + e[1] + " " + e[2] + " " + e[3]); }
    return sb.ToString(); } }
// Ángulo dominante de los bordes en una región (tensor de estructura), en grados: 0 = bordes horizontales. Sirve para
// medir el canteo del arma (zona del alza) y, como control, la inclinación del fondo (rejillas horizontales).
public static class Orient {
  public static double Angle(float[,] g, int x0, int y0, int w, int h) {
    double sxx = 0, syy = 0, sxy = 0;
    for (int y = y0 + 1; y < y0 + h - 1; y++) for (int x = x0 + 1; x < x0 + w - 1; x++) {
      double gx = g[y, x + 1] - g[y, x - 1], gy = g[y + 1, x] - g[y - 1, x]; sxx += gx * gx; syy += gy * gy; sxy += gx * gy; }
    // dirección del gradiente dominante; el borde es perpendicular
    double th = 0.5 * Math.Atan2(2 * sxy, sxx - syy); double edge = th + Math.PI / 2; double deg = edge * 180 / Math.PI;
    while (deg > 90) deg -= 180; while (deg < -90) deg += 180; return deg; }
  public static string Run(string dir, string regions) {
    var fs = System.IO.Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder(); var ci = CultureInfo.InvariantCulture;
    var rs = regions.Split(';').Select(p => { var a = p.Split(':'); return Tuple.Create(a[0], a[1].Split(',').Select(int.Parse).ToArray()); }).ToArray();
    foreach (var f in fs) { var g = Ana.Gray(f); sb.Append(Path.GetFileNameWithoutExtension(f).Split('_').Last().Replace(',', '.'));
      foreach (var r in rs) sb.Append(' ').Append(r.Item1).Append(' ').Append(Angle(g, r.Item2[0], r.Item2[1], r.Item2[2], r.Item2[3]).ToString("F2", ci));
      sb.AppendLine(); }
    return sb.ToString(); } }
// Seguimiento con máscara: del cuadro de referencia se toman solo los píxeles del parche más oscuros que Thr (el arma; el
// fondo que se ve por el anillo del guion o alrededor no cuenta). Cada cuadro se busca alrededor de la posición anterior
// (±R) contra la plantilla FIJA del cuadro de referencia: no acumula deriva. Salida: "idx t nombre dx dy error ...".
public static class MaskTrack {
  public static string Run(string dir, int refIdx, string patches, float thr, int R) {
    var fs = System.IO.Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var ci = CultureInfo.InvariantCulture;
    var ps = patches.Split(';').Select(p => { var a = p.Split(':'); return Tuple.Create(a[0], a[1].Split(',').Select(int.Parse).ToArray()); }).ToArray();
    var rg = Ana.Gray(fs[refIdx]); int np = ps.Length;
    var mx = new System.Collections.Generic.List<int>[np]; var my = new System.Collections.Generic.List<int>[np]; var mv = new System.Collections.Generic.List<float>[np];
    for (int k = 0; k < np; k++) { mx[k] = new System.Collections.Generic.List<int>(); my[k] = new System.Collections.Generic.List<int>(); mv[k] = new System.Collections.Generic.List<float>();
      var b = ps[k].Item2; for (int y = b[1]; y < b[1] + b[3]; y++) for (int x = b[0]; x < b[0] + b[2]; x++) if (rg[y, x] < thr) { mx[k].Add(x); my[k].Add(y); mv[k].Add(rg[y, x]); } }
    var px = new double[np]; var py = new double[np]; var sb = new StringBuilder();
    for (int i = 0; i < fs.Length; i++) { var g = Ana.Gray(fs[i]); int H = g.GetLength(0), W = g.GetLength(1);
      sb.Append(i).Append(' ').Append(Path.GetFileNameWithoutExtension(fs[i]).Split('_').Last().Replace(',', '.'));
      for (int k = 0; k < np; k++) { int cx = (int)Math.Round(px[k]), cy = (int)Math.Round(py[k]); var c = new double[2 * R + 1, 2 * R + 1]; double best = 1e30; int bx = 0, by = 0;
        for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { double s = 0; int n = mx[k].Count;
          for (int j = 0; j < n; j++) { int xx = mx[k][j] + cx + dx, yy = my[k][j] + cy + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) { s = 1e30; break; } s += Math.Abs(g[yy, xx] - mv[k][j]); }
          s /= Math.Max(n, 1); c[dy + R, dx + R] = s; if (s < best) { best = s; bx = dx; by = dy; } }
        double fx = bx, fy = by;
        if (bx > -R && bx < R) { double l = c[by + R, bx + R - 1], m = c[by + R, bx + R], r = c[by + R, bx + R + 1]; double den = l - 2 * m + r; if (den > 1e-9) fx += 0.5 * (l - r) / den; }
        if (by > -R && by < R) { double u = c[by + R - 1, bx + R], m = c[by + R, bx + R], d = c[by + R + 1, bx + R]; double den = u - 2 * m + d; if (den > 1e-9) fy += 0.5 * (u - d) / den; }
        px[k] = cx + fx; py[k] = cy + fy;
        sb.Append(' ').Append(ps[k].Item1).Append(' ').Append(px[k].ToString("F2", ci)).Append(' ').Append(py[k].ToString("F2", ci)).Append(' ').Append(best.ToString("F1", ci)); }
      sb.AppendLine(); }
    return sb.ToString(); } }
// Canteo del arma: ángulo del borde dominante (Orient.Angle) en una caja que sigue a un punto ya seguido (salida de
// MaskTrack: columnas dx dy del parche "anchor"). box = x,y,w,h en el cuadro de referencia.
public static class FollowOrient {
  public static string Run(string dir, string trackFile, int col, string box) {
    var fs = System.IO.Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var ci = CultureInfo.InvariantCulture;
    var b = box.Split(',').Select(int.Parse).ToArray(); var lines = File.ReadAllLines(trackFile).Where(l => l.Trim().Length > 0).ToArray(); var sb = new StringBuilder();
    for (int i = 0; i < Math.Min(fs.Length, lines.Length); i++) { var a = lines[i].Split(' '); double dx = double.Parse(a[col], ci), dy = double.Parse(a[col + 1], ci);
      var g = Ana.Gray(fs[i]); sb.Append(a[1]).Append(' ').Append(Orient.Angle(g, b[0] + (int)Math.Round(dx), b[1] + (int)Math.Round(dy), b[2], b[3]).ToString("F2", ci)).AppendLine(); }
    return sb.ToString(); } }
// Ángulo del borde largo del arma (lomo del cajón / riel) en una caja que sigue a un parche de MaskTrack: media (ángulo doble,
// pesada por |grad|^2) solo de los bordes con dirección entre Lo y Hi grados (y + = abajo, así se descartan los dientes del riel).
public static class EdgeBand {
  public static string Run(string dir, string trackFile, int col, string box, double lo, double hi) {
    var fs = System.IO.Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var ci = CultureInfo.InvariantCulture;
    var b = box.Split(',').Select(int.Parse).ToArray(); var lines = File.ReadAllLines(trackFile).Where(l => l.Trim().Length > 0).ToArray(); var sb = new StringBuilder();
    for (int i = 0; i < Math.Min(fs.Length, lines.Length); i++) { var a = lines[i].Split(' '); int ox = (int)Math.Round(double.Parse(a[col], ci)), oy = (int)Math.Round(double.Parse(a[col + 1], ci));
      var g = Ana.Gray(fs[i]); int H = g.GetLength(0), W = g.GetLength(1); double sc = 0, ss = 0, sw = 0;
      for (int y = Math.Max(1, b[1] + oy); y < Math.Min(H - 1, b[1] + oy + b[3]); y++) for (int x = Math.Max(1, b[0] + ox); x < Math.Min(W - 1, b[0] + ox + b[2]); x++) {
        double gx = g[y, x + 1] - g[y, x - 1], gy = g[y + 1, x] - g[y - 1, x]; double m = gx * gx + gy * gy; if (m < 400) continue;
        double e = Math.Atan2(gy, gx) * 180 / Math.PI + 90; while (e > 90) e -= 180; while (e <= -90) e += 180; if (e < lo || e > hi) continue;
        sc += m * Math.Cos(2 * e * Math.PI / 180); ss += m * Math.Sin(2 * e * Math.PI / 180); sw += m; }
      double ang = sw > 0 ? 0.5 * Math.Atan2(ss, sc) * 180 / Math.PI : double.NaN;
      sb.Append(a[1]).Append(' ').Append(ang.ToString("F2", ci)).Append(' ').Append((sw / 1e6).ToString("F2", ci)).AppendLine(); }
    return sb.ToString(); } }

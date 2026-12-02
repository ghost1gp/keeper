using System; using System.IO; using System.Linq; using System.Text; using System.Globalization;
// Sigue una pieza rígida (mirilla) cuadro a cuadro estimando posición Y ESCALA contra una plantilla del cuadro de referencia.
public static class ScaleTrack {
  static CultureInfo CI = CultureInfo.InvariantCulture;
  static float Bil(float[,] g, double x, double y) {
    int H = g.GetLength(0), W = g.GetLength(1); if (x < 0 || y < 0 || x >= W - 1 || y >= H - 1) return float.NaN;
    int x0 = (int)x, y0 = (int)y; double fx = x - x0, fy = y - y0;
    return (float)((g[y0, x0] * (1 - fx) + g[y0, x0 + 1] * fx) * (1 - fy) + (g[y0 + 1, x0] * (1 - fx) + g[y0 + 1, x0 + 1] * fx) * fy); }
  // Plantilla (tx,ty,tw,th) del cuadro ref; en cada cuadro busca escala s en [s0,s1] y centro dentro de (sx,sy,sw,sh)
  public static string Run(string dir, int refIdx, int tx, int ty, int tw, int th, int sx, int sy, int sw, int sh, double s0, double s1, double ds, int stride, int ps = 1) {
    var fs = Directory.GetFiles(dir, "f_*.jpg").OrderBy(f => f).ToArray(); var sb = new StringBuilder();
    if (refIdx < 0) refIdx = fs.Length + refIdx;
    var R = Ana.Gray(fs[refIdx]);
    // plantilla con la media quitada
    var T = new float[th, tw]; double mT = 0; for (int j = 0; j < th; j++) for (int i = 0; i < tw; i++) { T[j, i] = R[ty + j, tx + i]; mT += T[j, i]; } mT /= (tw * th);
    double cx0 = tx + tw / 2.0, cy0 = ty + th / 2.0;
    for (int k = 0; k < fs.Length; k++) {
      var G = Ana.Gray(fs[k]); double best = 1e30, bs = 1, bx = 0, by = 0;
      for (double s = s0; s <= s1 + 1e-9; s += ds) {
        for (int py = sy; py < sy + sh; py += ps) for (int px = sx; px < sx + sw; px += ps) {
          // el centro de la plantilla va en (px,py); la plantilla se estira por s
          double sg = 0; int n = 0; var vals = new float[(th / stride + 1) * (tw / stride + 1)]; int q = 0; bool bad = false;
          for (int j = 0; j < th; j += stride) { for (int i = 0; i < tw; i += stride) {
            double gx = px + (i - tw / 2.0) * s, gy = py + (j - th / 2.0) * s; float v = Bil(G, gx, gy); if (float.IsNaN(v)) { bad = true; break; } vals[q++] = v; sg += v; n++; } if (bad) break; }
          if (bad) continue; double mG = sg / n; q = 0; double e = 0;
          for (int j = 0; j < th; j += stride) for (int i = 0; i < tw; i += stride) { e += Math.Abs((vals[q++] - mG) - (T[j, i] - mT)); }
          e /= n; if (e < best) { best = e; bs = s; bx = px; by = py; } } }
      sb.AppendLine(string.Format(CI, "{0} {1} s={2:F3} x={3:F1} y={4:F1} e={5:F1}", k, Path.GetFileNameWithoutExtension(fs[k]).Split('_').Last().Replace(',', '.'), bs, bx - cx0, by - cy0, best)); }
    return sb.ToString(); } }

public static class SP {
  static System.Globalization.CultureInfo CI = System.Globalization.CultureInfo.InvariantCulture;
  static void Fft(double[] re, double[] im) {
    int n = re.Length;
    for (int i = 1, j = 0; i < n; i++) { int bit = n >> 1; for (; (j & bit) != 0; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int len = 2; len <= n; len <<= 1) { double ang = -2 * System.Math.PI / len; double wr = System.Math.Cos(ang), wi = System.Math.Sin(ang);
      for (int i = 0; i < n; i += len) { double cr = 1, ci = 0; for (int k = 0; k < len / 2; k++) {
        double ur = re[i + k], ui = im[i + k], vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci, vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
        re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi; double nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr; } } } }
  public static double[] Centers = { 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
  // Espectro en tercios de octava (dB, potencia media) de las ventanas [t+a, t+b] ms de cada tiro; canal: m=mid, s=side.
  public static double[] Third(string path, string times, double aMs, double bMs, string chan) {
    var d = A2.Load(path); int sr = A2.Rate[path]; int N = 16384; var acc = new double[N / 2]; int cnt = 0;
    foreach (var ts in times.Split(';')) { if (ts.Trim() == "") continue; double t = double.Parse(ts, CI);
      int s0 = (int)((t + aMs / 1000) * sr), s1 = (int)((t + bMs / 1000) * sr); int L = s1 - s0; if (L > N) L = N;
      var re = new double[N]; var im = new double[N];
      for (int i = 0; i < L; i++) { int k = s0 + i; if (k < 0 || k >= d[0].Length) continue; double w = 0.5 - 0.5 * System.Math.Cos(2 * System.Math.PI * i / (L - 1));
        re[i] = w * (chan == "s" ? 0.5 * (d[0][k] - d[1][k]) : 0.5 * (d[0][k] + d[1][k])); }
      Fft(re, im); for (int i = 0; i < N / 2; i++) acc[i] += (re[i] * re[i] + im[i] * im[i]) / L; cnt++; }
    var o = new double[Centers.Length];
    for (int c = 0; c < Centers.Length; c++) { double lo = Centers[c] / System.Math.Pow(2, 1.0 / 6), hi = Centers[c] * System.Math.Pow(2, 1.0 / 6); double s = 0;
      for (int i = (int)(lo * N / sr); i <= (int)(hi * N / sr) && i < N / 2; i++) s += acc[i]; o[c] = 10 * System.Math.Log10(s / cnt + 1e-14); }
    return o; }
}

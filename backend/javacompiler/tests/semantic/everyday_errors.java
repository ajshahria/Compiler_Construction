// Everyday Java: final, bitwise and ~ on floats, ?: of two types, long to int,
// jagged and 2D arrays, array arguments, casts and String -=.
class Errors {
    static int sum(int[] a) {
        return a.length;
    }

    static int grid(int[][] m) {
        return m[0];
    }

    public static void main(String[] args) {
        final int LIMIT = 10;
        LIMIT = 11;
        LIMIT++;
        LIMIT += 2;
        int n = 5;
        int[] v = new int[n];
        float f = 1.5f;
        float[] fs = {1.5f};
        int bad = f & 2;
        int worse = ~f;
        int mixed = n > 0 ? 1 : "one";
        long big = 5L;
        int small = big;
        int[][] m = {{1, 2}, {3}};
        int[][] g = new int[2][2];
        g[1] = 4;
        int w = g[0];
        int k = sum(fs);
        int j = sum(n);
        int q = grid(v);
        boolean flag = (boolean) n;
        int i = (int) "hi";
        String s = "a";
        s -= 1;
    }
}

// flags: --asm
// Assembly for array parameters (with their hidden lengths), 2D arrays, casts,
// bitwise operators, ?:, compound assignment and i++ inside an expression.
class AsmEveryday {
    static int total(int[][] m) {
        int s = 0;
        for (int i = 0; i < m.length; i++)
            for (int j = 0; j < m[i].length; j++)
                s += m[i][j];
        return s;
    }

    static int sum(int[] a) {
        int s = 0;
        for (int x : a)
            s += x;
        return s;
    }

    public static void main(String[] args) {
        int[] a = {1, 2, 3, 4};
        int i = 0;
        a[i++] = 0x10;
        int[][] g = {{1, 2}, {3, 4}};
        g[1][1] *= 5;
        float f = (float) sum(a) / 3;
        int bits = (sum(a) << 1) ^ 5;
        System.out.println(i);
        System.out.println(f);
        System.out.println(bits);
        System.out.println(~bits & 0xFF);
        System.out.println(i > 0 ? (int) f : -1);
        System.out.println(total(g));
        int x, y;
        x = y = 3;
        x += y--;
        System.out.println(x * 10 + y);
    }
}

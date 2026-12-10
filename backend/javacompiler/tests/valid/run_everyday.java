// flags: --run
// Everyday Java: several variables per declaration, x = y = 0, += and the other
// compound assignments, ++ and -- inside expressions, ?:, casts, final, long,
// double, 2.5f, 100L, 0x1F, 1e3, 1_000, bitwise operators, commas in a for,
// array parameters, 2D arrays, String arrays, int a[] = {...}, static fields
// and System.out.println();. The output is the same as java's.
public class Everyday {
    static int calls = 0;
    static final int SIZE = 4;

    static int sum(int[] a) {
        calls++;
        int s = 0;
        for (int i = 0; i < a.length; i++)
            s += a[i];
        return s;
    }

    static int total(int[][] m) {
        int s = 0;
        for (int i = 0; i < m.length; i++)
            for (int j = 0; j < m[i].length; j++)
                s += m[i][j];
        return s;
    }

    static void fill(int[] a, int v) {
        for (int i = 0; i < a.length; i++)
            a[i] = v * i;
    }

    static int first(int arr[]) {
        int best = arr[0];
        for (int x : arr)
            best = x > best ? x : best;
        return best;
    }

    public static void main(String[] args) {
        int a = 1, b = 2, c;
        c = a + b;
        System.out.println(a + " " + b + " " + c);
        int x, y, z;
        x = y = z = 7;
        System.out.println(x + y + z);
        x += 3;
        y -= 2;
        z *= 2;
        x /= 2;
        y %= 3;
        System.out.println(x + " " + y + " " + z);
        int bits = 0x1F;
        bits &= 6;
        bits |= 32;
        bits ^= 5;
        bits <<= 2;
        bits >>= 1;
        System.out.println(bits + " " + (12 & 10) + " " + (12 | 3) + " " + (12 ^ 10) + " " + (~5) + " " + (1 << 4) + " " + (-16 >> 2));
        double d = 2.5;
        double e = 1e3;
        float f = 2.5f;
        System.out.println(d * 2 + " " + e + " " + f);
        long big = 3000000000L;
        big = big * 2;
        long l = 100L;
        System.out.println(big + " " + (l + 1));
        int i = 0;
        int[] arr = new int[5];
        arr[i++] = 10;
        arr[i++] = 20;
        System.out.println(i + " " + arr[0] + " " + arr[1]);
        int k = ++i;
        System.out.println(k + " " + i--);
        ++i;
        --i;
        System.out.println(i);
        int m = x > 3 ? 100 : 200;
        System.out.println(m + " " + (x < 3 ? "small" : "big"));
        int t = (int) 3.99;
        double q = (double) 7 / 2;
        char ch = (char) 66;
        int code = (int) 'A';
        System.out.println(t + " " + q + " " + ch + " " + code);
        final int LIMIT = 3;
        for (int p = 0, r = 10; p < r; p += 3, r -= 3)
            System.out.print(p + "-" + r + " ");
        System.out.println();
        int[] data = {5, 1, 4};
        System.out.println(sum(data) + " " + first(data) + " " + calls);
        fill(arr, 3);
        System.out.println(arr[4] + " " + sum(arr) + " " + calls);
        int[][] grid = new int[2][3];
        for (int r = 0; r < grid.length; r++)
            for (int s = 0; s < grid[r].length; s++)
                grid[r][s] = r * 10 + s;
        int[][] g2 = {{1, 2, 3}, {4, 5, 6}};
        g2[1][2]++;
        g2[0][0] += 10;
        System.out.println(grid[1][2] + " " + total(grid) + " " + g2[0][0] + " " + g2[1][2] + " " + total(g2));
        String[] names = {"Ada", "Linus"};
        names[1] = "Grace";
        String all = "";
        for (int n = 0; n < names.length; n++)
            all += names[n] + ";";
        System.out.println(all + " " + names.length);
        int nums[] = {9, 8, 7};
        int[] sized = new int[SIZE];
        sized[SIZE - 1] = LIMIT;
        System.out.println(nums[2] + " " + sized.length + " " + sized[3]);
        boolean both = true & false;
        boolean either = true | false;
        System.out.println(both + " " + either + " " + (true ^ true));
        char letter = 'a';
        letter++;
        letter += 2;
        System.out.println(letter);
        String s = "n=";
        s += 5;
        System.out.println(s);
        int h = 1_000;
        System.out.println(h + 017);
    }
}

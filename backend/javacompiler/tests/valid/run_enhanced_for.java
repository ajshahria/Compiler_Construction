// flags: --run
// Enhanced for over an array: break, continue, nesting, float and char arrays.
public class Main {
    public static void main(String[] args) {
        int[] arr = {10, 20, 30, 40, 50};
        for (int x : arr) {
            System.out.print(x + " ");
        }
        System.out.println("");

        int sum = 0;
        for (int x : arr) {
            if (x == 20) continue;
            if (x == 50) break;
            sum = sum + x;
        }
        System.out.println("sum = " + sum);

        int[] small = {1, 2, 3};
        for (int a : small)
            for (int b : small)
                System.out.print(a * b + " ");
        System.out.println("");

        float[] scaled = {1.5, 2.5};
        for (float f : scaled) System.out.print(f * 2 + " ");
        System.out.println("");

        char[] word = {'h', 'e', 'y'};
        for (char c : word) System.out.print(c + "-");
        System.out.println("");

        int[] zeros = new int[3];
        int count = 0;
        for (int z : zeros) count = count + 1 + z;
        System.out.println(count);
    }
}

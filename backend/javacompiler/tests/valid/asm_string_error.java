// flags: --asm
// --asm does not translate strings; a char alone is fine (see the C tests).
class AsmString {
    public static void main(String[] args) {
        String s = "hi";
        System.out.println(s);
    }
}

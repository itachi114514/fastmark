# Formula layout examples

The inline examples include text on either side so you can check the baseline and line height.

### 01 Subscripts and superscripts

Abc $x_i^2+y_{ij}$ xyz

### 02 Nested fractions

$$
\frac{1}{1+\sqrt{\frac{x}{y}}}
$$

### 03 Three forms of inline fractions

Abc $\frac{a}{b}+\dfrac{a}{b}+\tfrac12$ xyz

### 04 Radical with an explicit index

$$
\sqrt[3]{x^2+y^2}
$$

### 05 Inline sums and products

Abc $\sum_{i=1}^n i + \prod_{j=1}^n j$ xyz

### 06 Display sums and products

$$
\sum_{i=1}^n i + \prod_{j=1}^n j
$$

### 07 Inline integral

Abc $\int_0^1 f(x)\,\mathrm{d}x$ xyz

### 08 Display integral

$$
\int_0^1 f(x)\,\mathrm{d}x
$$

### 09 Explicit limit placement

$$
\int\limits_0^1 x\,dx+\sum\nolimits_{i=1}^n i
$$

### 10 Inline limit

Abc $\lim_{n\to\infty}a_n$ xyz

### 11 Display limit

$$
\lim_{n\to\infty}a_n
$$

### 12 Aligned equals signs

$$
\begin{aligned}x&=1\\x+y+z&=2\end{aligned}
$$

### 13 Piecewise function

$$
\begin{cases}x^2,&x\ge0\\-x,&x<0\end{cases}
$$

### 14 Matrix multiplication

$$
\begin{pmatrix}1&27\\0&1\end{pmatrix}\begin{bmatrix}x\\y\end{bmatrix}
$$

### 15 Array column alignment

$$
\begin{array}{lr}123&4\\5&678\end{array}
$$

### 16 One-sided delimiter

$$
\left.\frac{d}{dx}\left(x^2\right)\right|_{x=1}
$$

### 17 Norm with a subscript

$$
\left\lVert\boldsymbol\gamma'(\theta)\right\rVert_2
$$

### 18 Derivative primes

Abc $f'(x)+f''(x)+x^{\prime}$ xyz

### 19 Binomial coefficient

$$
\binom{n}{k}=\frac{n!}{k!(n-k)!}
$$

### 20 Single-character accents

$$
\hat x+\bar y+\vec v+\dot z+\ddot q
$$

### 21 Overbraces and underbraces with annotations

$$
\overbrace{a+b+c}^{n}+\underbrace{x+y}_{m}
$$

### 22 Overlines, underlines, and wide accents

$$
\overline{AB}\quad\underline{CD}\quad\widehat{ABC}
$$

### 23 Math alphabets

$$
\mathbb R\quad\mathsf T\quad\mathrm{sin}\quad\mathbf{v}\quad\mathcal F
$$

### 24 Congruence and modulo

Abc $a\equiv b\pmod{n}\quad a\bmod n$ xyz

### 25 Custom operators and expectation

$$
\operatorname{Var}(X)=\mathbb E[X^2]-\mathbb E[X]^2
$$

### 26 Set operations

Abc $x\in A\cap B,\quad y\notin\varnothing$ xyz

### 27 Labeled arrow and equals sign

$$
a\xrightarrow{f}b\quad A\overset{!}{=}B
$$

### 28 Multiline summation subscript

$$
\sum_{\substack{1\le i\le n\\i\ne j}}a_i
$$

### 29 Centered multiline equations

$$
\begin{gathered}x=1\\x+y+z=2\end{gathered}
$$

### 30 Chinese text inside a formula

Abc $x\text{ 当 }y>0$ xyz

### 31 Arguments without braces

Abc $\sqrt x+\frac12+\binom nk$ xyz

### 32 Nested fractions and radicals

$$
\frac{1}{\sqrt{1+\dfrac{1}{x}}}
$$

### 33 Inline parentheses and powers

Abc $\left(\frac{a}{b}\right)^2$ xyz

### 34 Two pairs of aligned equals signs

$$
\begin{aligned}a&=b&x+y&=z\\u+v&=w&x&=y\end{aligned}
$$

### 35 Boxed equation

$$
\boxed{x^2+y^2=1}
$$

### 36 Greek letters

Abc $\alpha+\beta=\theta,\quad\pi\approx3.14$ xyz

### 37 Vertical bars and fixed-size delimiters

$$
\lVert u\rVert_2+\bigl\lvert v\bigr\rvert
$$

### 38 Brace and bracket aliases

$$
\left\lbrace x\in A\right\rbrace_{i=1} + \left\lbrack y\right\rbrack^2
$$

### 39 Half-open interval

$$
x\in\left(0,1\right]+y
$$

### 40 Inner product and floor

$$
\left\langle u,v\right\rangle+\left\lfloor x\right\rfloor
$$

### 41 Arrow labels above and below

$$
A\xleftarrow[g]{\text{long label}}B\xrightarrow[f]{h}C
$$

### 42 Annotations above and below symbols

$$
a\overset{!}{=} b\underset{?}{=}c
$$

### 43 Local display style in inline math

Abc ${\displaystyle\sum_{i=1}^n i}+\sum_{i=1}^n i$ xyz

### 44 Local text style in display math

$$
{\textstyle\sum_{i=1}^n i}+\sum_{i=1}^n i
$$

### 45 Indexed radical with an unbraced argument

$$
\sqrt[3]x+\frac{\hat x}{\sqrt y}
$$

### 46 Conditional probability

$$
P\left(A\middle| B\right)=\frac{P(A\cap B)}{P(B)}
$$

### 47 Small matrix

$$
\left(\begin{smallmatrix}a&b\\c&d\end{smallmatrix}\right)
$$

### 48 Piecewise function in an aligned environment

$$
\begin{aligned}f(x)&=\begin{cases}1&x>0\\0&x\le0\end{cases}\\g(x)&=0\end{aligned}
$$

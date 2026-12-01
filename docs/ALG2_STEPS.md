# Algebra 2 factoring steps (branch `alg2-steps`)

## Before

State of `optimize` (`hostgiac-worktree -S`), before any change on this branch. Each problem below is the
exact text printed by `-S -e "factor(...)"` (the line `FlowCE answer:` is the console answer the chain must end at).
The user's examples are: 1 `6x^2*y+9x*y^2` (the brief's own GCF example), 2 `100x^4-121y^6`, 3 `8x^3+27`,
4 `10x^3+5x^2+2xy+y`, 6 `6x^2-13x-28`, 7 `x^4-18x^2-40`, 8 `64x^6-729y^3`. The other two or three per method are mine.

| # | Method | Meets the request? |
|---|---|---|
| 1 | GCF first, with variables | Yes. `6x^2y+9xy^2`, `4a^3b^2+10a^2b^3`, `12x^3-18x^2+6x` (GCF, then the rest) all show the labeled GCF step. |
| 2 | Difference of squares, higher powers | Yes: `(10x^2)^2-(11y^3)^2`, `x^8-81y^4` recurses. |
| 3 | Sum / difference of cubes with SOAP | Partly: titles and formula `a^3+b^3=(a+b)(a^2-ab+b^2)`; **no SOAP sign rule anywhere**. |
| 4 | Four-term grouping | Yes (`10x^3+5x^2+2xy+y`, `x^3+3x^2+2x+6`, `xy+2x+3y+6`). |
| 5 | Trinomials, a = 1 | Yes ("Two numbers: product c, sum b" then the factored line). |
| 6 | Trinomials, a > 1, ac method | Yes: ac product and the two numbers (title "Split the middle term (ac method)", line `6*(-28)=-168,8+(-21)=-13`), the split line, "Factor by grouping", the result. All four parts are visible. |
| 7 | Quadratic form | Partly: the two numbers are found, but nothing says "quadratic form" or shows `u = x^2`. |
| 8 | Mixed: squares first, then keep going | Yes for inputs that are both (`x^6-64`, `x^6-y^6`, `64x^6-729y^6`, `x^12-1`). The user's `64x^6-729y^3` is **not** a difference of squares (729y^3 is not a square): it is a difference of cubes only, and is shown as that. |
| 9 | Final check, multiply back | **Missing.** |

### Raw output

```
== factor(6x^2*y+9x*y^2)   [ok, 1 steps, 5 ms]
  Factor out the greatest common factor:  6*x^2*y+9*x*y^2=(3*x*y*(2*x+3*y))
   FlowCE answer: 3*y*x*(2*x+3*y)
== factor(12x^3-18x^2+6x)   [ok, 6 steps, 5 ms]
  Factor out the greatest common factor:  12*x^3-18*x^2+6*x=(6*x*(2*x^2-3*x+1))
  Split the middle term (ac method):  2*1=2,(-2)+(-1)=-3
  = 2*x^2-3*x+1=(2*x^2-2*x-x+1)
  Factor by grouping:  2*x^2-3*x+1=2*x*(x-1)-1*(x-1)
  = 2*x^2-3*x+1=(2*x-1)*(x-1)
  = 12*x^3-18*x^2+6*x=(6*x*(2*x-1)*(x-1))
   FlowCE answer: 6*x*(x-1)*(2*x-1)
== factor(4a^3b^2+10a^2b^3)   [ok, 1 steps, 5 ms]
  Factor out the greatest common factor:  4*a^3*b^2+10*a^2*b^3=(2*a^2*b^2*(2*a+5*b))
   FlowCE answer: 2*b^2*a^2*(2*a+5*b)
== factor(100x^4-121y^6)   [ok, 1 steps, 6 ms]
  Difference of squares:  100*x^4-121*y^6=(10*x^2)^2-(11*y^3)^2=(10*x^2-11*y^3)*(10*x^2+11*y^3)
   FlowCE answer: (10*x^2+11*y^3)*(10*x^2-11*y^3)
== factor(49x^2-36)   [ok, 1 steps, 5 ms]
  Difference of squares:  49*x^2-36=(7*x)^2-6^2=(7*x-6)*(7*x+6)
   FlowCE answer: (7*x-6)*(7*x+6)
== factor(x^8-81y^4)   [ok, 3 steps, 6 ms]
  Difference of squares:  x^8-81*y^4=(x^4)^2-(9*y^2)^2=(x^4-9*y^2)*(x^4+9*y^2)
  Difference of squares:  x^4-9*y^2=(x^2)^2-(3*y)^2=(x^2-3*y)*(x^2+3*y)
  = x^8-81*y^4=((x^2-3*y)*(x^2+3*y)*(x^4+9*y^2))
   FlowCE answer: -(9*y^2+x^4)*(3*y-x^2)*(3*y+x^2)
== factor(8x^3+27)   [ok, 1 steps, 5 ms]
  Sum of cubes:  8*x^3+27=(2*x)^3+3^3=(2*x+3)*(4*x^2-6*x+9)
   FlowCE answer: (2*x+3)*(4*x^2-6*x+9)
== factor(x^3-64y^3)   [ok, 1 steps, 5 ms]
  Difference of cubes:  x^3-64*y^3=x^3-(4*y)^3=(x-4*y)*(x^2+16*y^2+4*x*y)
   FlowCE answer: (x-4*y)*(x^2+16*y^2+4*x*y)
== factor(27a^3+125b^3)   [ok, 1 steps, 5 ms]
  Sum of cubes:  27*a^3+125*b^3=(3*a)^3+(5*b)^3=(3*a+5*b)*(9*a^2+25*b^2-15*a*b)
   FlowCE answer: (3*a+5*b)*(9*a^2+25*b^2-15*a*b)
== factor(10x^3+5x^2+2x*y+y)   [ok, 2 steps, 5 ms]
  Factor by grouping:  10*x^3+5*x^2+2*x*y+y=(10*x^3+5*x^2)+(2*x*y+y)=5*x^2*(2*x+1)+y*(2*x+1)
  = 10*x^3+5*x^2+2*x*y+y=(5*x^2+y)*(2*x+1)
   FlowCE answer: (2*x+1)*(y+5*x^2)
== factor(x^3+3x^2+2x+6)   [ok, 2 steps, 5 ms]
  Factor by grouping:  x^3+3*x^2+2*x+6=(x^3+3*x^2)+(2*x+6)=x^2*(x+3)+2*(x+3)
  = x^3+3*x^2+2*x+6=(x^2+2)*(x+3)
   FlowCE answer: (x+3)*(x^2+2)
== factor(xy+2x+3y+6)   [ok, 2 steps, 5 ms]
  Factor by grouping:  x*y+2*x+3*y+6=(x*y+2*x)+(3*y+6)=x*(y+2)+3*(y+2)
  = x*y+2*x+3*y+6=(x+3)*(y+2)
   FlowCE answer: (y+2)*(x+3)
== factor(x^2-5x+6)   [ok, 2 steps, 5 ms]
  Two numbers: product c, sum b:  (-2)*(-3)=6,(-2)+(-3)=-5
  = x^2-5*x+6=(x-2)*(x-3)
   FlowCE answer: (x-2)*(x-3)
== factor(x^2+7x+12)   [ok, 2 steps, 5 ms]
  Two numbers: product c, sum b:  3*4=12,3+4=7
  = x^2+7*x+12=(x+3)*(x+4)
   FlowCE answer: (x+3)*(x+4)
== factor(x^2-2x-15)   [ok, 2 steps, 5 ms]
  Two numbers: product c, sum b:  3*(-5)=-15,3+(-5)=-2
  = x^2-2*x-15=(x+3)*(x-5)
   FlowCE answer: (x+3)*(x-5)
== factor(6x^2-13x-28)   [ok, 4 steps, 5 ms]
  Split the middle term (ac method):  6*(-28)=-168,8+(-21)=-13
  = 6*x^2-13*x-28=(6*x^2+8*x-21*x-28)
  Factor by grouping:  6*x^2-13*x-28=2*x*(3*x+4)-7*(3*x+4)
  = 6*x^2-13*x-28=(2*x-7)*(3*x+4)
   FlowCE answer: (3*x+4)*(2*x-7)
== factor(2x^2+7x+3)   [ok, 4 steps, 5 ms]
  Split the middle term (ac method):  2*3=6,6+1=7
  = 2*x^2+7*x+3=(2*x^2+6*x+x+3)
  Factor by grouping:  2*x^2+7*x+3=2*x*(x+3)+1*(x+3)
  = 2*x^2+7*x+3=(2*x+1)*(x+3)
   FlowCE answer: (2*x+1)*(x+3)
== factor(12x^2-7x-10)   [ok, 4 steps, 5 ms]
  Split the middle term (ac method):  12*(-10)=-120,8+(-15)=-7
  = 12*x^2-7*x-10=(12*x^2+8*x-15*x-10)
  Factor by grouping:  12*x^2-7*x-10=4*x*(3*x+2)-5*(3*x+2)
  = 12*x^2-7*x-10=(4*x-5)*(3*x+2)
   FlowCE answer: (3*x+2)*(4*x-5)
== factor(x^4-18x^2-40)   [ok, 6 steps, 6 ms]
  Two numbers: product c, sum b:  2*(-20)=-40,2+(-20)=-18
  = x^4-18*x^2-40=(x^2+2)*(x^2-20)
  No whole numbers: roots by the formula:  x=(±sqrt(80))/2
  = x=-2*sqrt(5),x=2*sqrt(5)
  = x^2-20=(x+2*sqrt(5))*(x-2*sqrt(5))
  = x^4-18*x^2-40=((x^2+2)*(x+2*sqrt(5))*(x-2*sqrt(5)))
   FlowCE answer: (x^2+2)*(x+2*sqrt(5))*(x-2*sqrt(5))
== factor(x^4-5x^2+4)   [ok, 6 steps, 6 ms]
  Two numbers: product c, sum b:  (-1)*(-4)=4,(-1)+(-4)=-5
  = x^4-5*x^2+4=(x^2-1)*(x^2-4)
  Difference of squares:  x^2-1=x^2-1^2=(x-1)*(x+1)
  = x^4-5*x^2+4=((x-1)*(x+1)*(x^2-4))
  Difference of squares:  x^2-4=x^2-2^2=(x-2)*(x+2)
  = x^4-5*x^2+4=((x-1)*(x+1)*(x-2)*(x+2))
   FlowCE answer: (x-1)*(x+1)*(x-2)*(x+2)
== factor(x^6+7x^3-8)   [ok, 6 steps, 6 ms]
  Two numbers: product c, sum b:  (-1)*8=-8,(-1)+8=7
  = x^6+7*x^3-8=(x^3-1)*(x^3+8)
  Difference of cubes:  x^3-1=x^3-1^3=(x-1)*(x^2+x+1)
  = x^6+7*x^3-8=((x-1)*(x^2+x+1)*(x^3+8))
  Sum of cubes:  x^3+8=x^3+2^3=(x+2)*(x^2-2*x+4)
  = x^6+7*x^3-8=((x-1)*(x^2+x+1)*(x+2)*(x^2-2*x+4))
   FlowCE answer: (x-1)*(x+2)*(x^2+x+1)*(x^2-2*x+4)
== factor(64x^6-729y^3)   [ok, 1 steps, 6 ms]
  Difference of cubes:  64*x^6-729*y^3=(4*x^2)^3-(9*y)^3=(4*x^2-9*y)*(16*x^4+36*x^2*y+81*y^2)
   FlowCE answer: -(9*y-4*x^2)*(16*x^4+81*y^2+36*y*x^2)
== factor(x^6-64)   [ok, 5 steps, 6 ms]
  Difference of squares:  x^6-64=(x^3)^2-8^2=(x^3-8)*(x^3+8)
  Difference of cubes:  x^3-8=x^3-2^3=(x-2)*(x^2+2*x+4)
  = x^6-64=((x-2)*(x^2+2*x+4)*(x^3+8))
  Sum of cubes:  x^3+8=x^3+2^3=(x+2)*(x^2-2*x+4)
  = x^6-64=((x-2)*(x^2+2*x+4)*(x+2)*(x^2-2*x+4))
   FlowCE answer: (x-2)*(x+2)*(x^2-2*x+4)*(x^2+2*x+4)
== factor(x^6-y^6)   [ok, 5 steps, 6 ms]
  Difference of squares:  x^6-y^6=(x^3)^2-(y^3)^2=(x^3-y^3)*(x^3+y^3)
  Difference of cubes:  x^3-y^3=x^3-y^3=(x-y)*(x^2+y^2+x*y)
  = x^6-y^6=((x-y)*(x^2+y^2+x*y)*(x^3+y^3))
  Sum of cubes:  x^3+y^3=x^3+y^3=(x+y)*(x^2+y^2-x*y)
  = x^6-y^6=((x-y)*(x^2+y^2+x*y)*(x+y)*(x^2+y^2-x*y))
   FlowCE answer: (x-y)*(x+y)*(x^2+y^2+x*y)*(x^2+y^2-x*y)
== factor(64x^6-729y^6)   [ok, 5 steps, 6 ms]
  Difference of squares:  64*x^6-729*y^6=(8*x^3)^2-(27*y^3)^2=(8*x^3-27*y^3)*(8*x^3+27*y^3)
  Difference of cubes:  8*x^3-27*y^3=(2*x)^3-(3*y)^3=(2*x-3*y)*(4*x^2+9*y^2+6*x*y)
  = 64*x^6-729*y^6=((2*x-3*y)*(4*x^2+9*y^2+6*x*y)*(8*x^3+27*y^3))
  Sum of cubes:  8*x^3+27*y^3=(2*x)^3+(3*y)^3=(2*x+3*y)*(4*x^2+9*y^2-6*x*y)
  = 64*x^6-729*y^6=((2*x-3*y)*(4*x^2+9*y^2+6*x*y)*(2*x+3*y)*(4*x^2+9*y^2-6*x*y))
   FlowCE answer: (2*x+3*y)*(4*x^2+9*y^2-6*x*y)*(2*x-3*y)*(4*x^2+9*y^2+6*x*y)
== factor(x^12-1)   [ok, 9 steps, 7 ms]
  Difference of squares:  x^12-1=(x^6)^2-1^2=(x^6-1)*(x^6+1)
  Difference of squares:  x^6-1=(x^3)^2-1^2=(x^3-1)*(x^3+1)
  = x^12-1=((x^3-1)*(x^3+1)*(x^6+1))
  Difference of cubes:  x^3-1=x^3-1^3=(x-1)*(x^2+x+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x^3+1)*(x^6+1))
  Sum of cubes:  x^3+1=x^3+1^3=(x+1)*(x^2-x+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x+1)*(x^2-x+1)*(x^6+1))
  Sum of cubes:  x^6+1=(x^2)^3+1^3=(x^2+1)*(x^4-x^2+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x+1)*(x^2-x+1)*(x^2+1)*(x^4-x^2+1))
   FlowCE answer: (x-1)*(x+1)*(x^2+1)*(x^2+x+1)*(x^2-x+1)*(x^4-x^2+1)
```


## After

Branch `alg2-steps`. Same inputs as "Before", new output of `hostgiac-worktree -S`.

| # | Method | Result |
|---|---|---|
| 1 | GCF with variables | Already worked; gains the check step: `3*x*y*(2*x+3*y)=(6*x^2*y+9*x*y^2)`. |
| 2 | Difference of squares, higher powers | Already worked; gains the check step. |
| 3 | Sum/difference of cubes, SOAP | **Changed.** After the cubes line a step "SOAP: Same, Opposite, Always Positive" shows the three signed terms in that order: `+3  -6x  +9` (sum `8x^3+27`), `-4y  +4xy  +16y^2` (difference `x^3-64y^3`). |
| 4 | Four-term grouping | Already worked; gains the check step. |
| 5 | Trinomials a = 1 | Already worked; gains the check step. |
| 6 | Trinomials a > 1, ac method | Already worked (ac product, the two numbers, the split line, grouping, result were all visible); gains the check step. |
| 7 | Quadratic form | **Changed.** First line "Quadratic form: substitute u": `x^4-18*x^2-40=u^2-18*u-40,u=x^2`, then the unchanged two-numbers step. The chain still ends at giac's answer (x^2-20 goes on to `(x+2sqrt(5))(x-2sqrt(5))`). |
| 8 | Mixed | Already worked for inputs that are both squares and cubes (squares first: `x^6-64`, `x^6-y^6`, `64x^6-729y^6`, `x^12-1`); gains SOAP lines and the check step. The user's `64x^6-729y^3` is a difference of cubes only (729y^3 is not a square); it is shown as that. |
| 9 | Final check | **Added.** "Check: multiply the factors", last step before the answer box: `(x-2)*(x-3)=(x^2-5*x+6)`. |

### Output

```
== factor(6x^2*y+9x*y^2)   [ok, 2 steps]
  Factor out the greatest common factor:  6*x^2*y+9*x*y^2=(3*x*y*(2*x+3*y))
  Check: multiply the factors:  3*x*y*(2*x+3*y)=(6*x^2*y+9*x*y^2)
   FlowCE answer: 3*y*x*(2*x+3*y)
== factor(12x^3-18x^2+6x)   [ok, 7 steps]
  Factor out the greatest common factor:  12*x^3-18*x^2+6*x=(6*x*(2*x^2-3*x+1))
  Split the middle term (ac method):  2*1=2,(-2)+(-1)=-3
  = 2*x^2-3*x+1=(2*x^2-2*x-x+1)
  Factor by grouping:  2*x^2-3*x+1=2*x*(x-1)-1*(x-1)
  = 2*x^2-3*x+1=(2*x-1)*(x-1)
  = 12*x^3-18*x^2+6*x=(6*x*(2*x-1)*(x-1))
  Check: multiply the factors:  6*x*(2*x-1)*(x-1)=(12*x^3-18*x^2+6*x)
   FlowCE answer: 6*x*(x-1)*(2*x-1)
== factor(4a^3b^2+10a^2b^3)   [ok, 2 steps]
  Factor out the greatest common factor:  4*a^3*b^2+10*a^2*b^3=(2*a^2*b^2*(2*a+5*b))
  Check: multiply the factors:  2*a^2*b^2*(2*a+5*b)=(4*a^3*b^2+10*a^2*b^3)
   FlowCE answer: 2*b^2*a^2*(2*a+5*b)
== factor(100x^4-121y^6)   [ok, 2 steps]
  Difference of squares:  100*x^4-121*y^6=(10*x^2)^2-(11*y^3)^2=(10*x^2-11*y^3)*(10*x^2+11*y^3)
  Check: multiply the factors:  (10*x^2-11*y^3)*(10*x^2+11*y^3)=(100*x^4-121*y^6)
   FlowCE answer: (10*x^2+11*y^3)*(10*x^2-11*y^3)
== factor(49x^2-36)   [ok, 2 steps]
  Difference of squares:  49*x^2-36=(7*x)^2-6^2=(7*x-6)*(7*x+6)
  Check: multiply the factors:  (7*x-6)*(7*x+6)=(49*x^2-36)
   FlowCE answer: (7*x-6)*(7*x+6)
== factor(x^8-81y^4)   [ok, 4 steps]
  Difference of squares:  x^8-81*y^4=(x^4)^2-(9*y^2)^2=(x^4-9*y^2)*(x^4+9*y^2)
  Difference of squares:  x^4-9*y^2=(x^2)^2-(3*y)^2=(x^2-3*y)*(x^2+3*y)
  = x^8-81*y^4=((x^2-3*y)*(x^2+3*y)*(x^4+9*y^2))
  Check: multiply the factors:  (x^2-3*y)*(x^2+3*y)*(x^4+9*y^2)=(x^8-81*y^4)
   FlowCE answer: -(9*y^2+x^4)*(3*y-x^2)*(3*y+x^2)
== factor(8x^3+27)   [ok, 3 steps]
  Sum of cubes:  8*x^3+27=(2*x)^3+3^3=(2*x+3)*(4*x^2-6*x+9)
  SOAP: Same, Opposite, Always Positive:  +3,-6*x,+9
  Check: multiply the factors:  (2*x+3)*(4*x^2-6*x+9)=(8*x^3+27)
   FlowCE answer: (2*x+3)*(4*x^2-6*x+9)
== factor(x^3-64y^3)   [ok, 3 steps]
  Difference of cubes:  x^3-64*y^3=x^3-(4*y)^3=(x-4*y)*(x^2+16*y^2+4*x*y)
  SOAP: Same, Opposite, Always Positive:  -4*y,+4*x*y,+16*y^2
  Check: multiply the factors:  (x-4*y)*(x^2+16*y^2+4*x*y)=(x^3-64*y^3)
   FlowCE answer: (x-4*y)*(x^2+16*y^2+4*x*y)
== factor(27a^3+125b^3)   [ok, 3 steps]
  Sum of cubes:  27*a^3+125*b^3=(3*a)^3+(5*b)^3=(3*a+5*b)*(9*a^2+25*b^2-15*a*b)
  SOAP: Same, Opposite, Always Positive:  +5*b,-15*a*b,+25*b^2
  Check: multiply the factors:  (3*a+5*b)*(9*a^2+25*b^2-15*a*b)=(27*a^3+125*b^3)
   FlowCE answer: (3*a+5*b)*(9*a^2+25*b^2-15*a*b)
== factor(10x^3+5x^2+2x*y+y)   [ok, 3 steps]
  Factor by grouping:  10*x^3+5*x^2+2*x*y+y=(10*x^3+5*x^2)+(2*x*y+y)=5*x^2*(2*x+1)+y*(2*x+1)
  = 10*x^3+5*x^2+2*x*y+y=(5*x^2+y)*(2*x+1)
  Check: multiply the factors:  (5*x^2+y)*(2*x+1)=(10*x^3+5*x^2+2*x*y+y)
   FlowCE answer: (2*x+1)*(y+5*x^2)
== factor(x^3+3x^2+2x+6)   [ok, 3 steps]
  Factor by grouping:  x^3+3*x^2+2*x+6=(x^3+3*x^2)+(2*x+6)=x^2*(x+3)+2*(x+3)
  = x^3+3*x^2+2*x+6=(x^2+2)*(x+3)
  Check: multiply the factors:  (x^2+2)*(x+3)=(x^3+3*x^2+2*x+6)
   FlowCE answer: (x+3)*(x^2+2)
== factor(xy+2x+3y+6)   [ok, 3 steps]
  Factor by grouping:  x*y+2*x+3*y+6=(x*y+2*x)+(3*y+6)=x*(y+2)+3*(y+2)
  = x*y+2*x+3*y+6=(x+3)*(y+2)
  Check: multiply the factors:  (x+3)*(y+2)=(x*y+2*x+3*y+6)
   FlowCE answer: (y+2)*(x+3)
== factor(x^2-5x+6)   [ok, 3 steps]
  Two numbers: product c, sum b:  (-2)*(-3)=6,(-2)+(-3)=-5
  = x^2-5*x+6=(x-2)*(x-3)
  Check: multiply the factors:  (x-2)*(x-3)=(x^2-5*x+6)
   FlowCE answer: (x-2)*(x-3)
== factor(x^2+7x+12)   [ok, 3 steps]
  Two numbers: product c, sum b:  3*4=12,3+4=7
  = x^2+7*x+12=(x+3)*(x+4)
  Check: multiply the factors:  (x+3)*(x+4)=(x^2+7*x+12)
   FlowCE answer: (x+3)*(x+4)
== factor(x^2-2x-15)   [ok, 3 steps]
  Two numbers: product c, sum b:  3*(-5)=-15,3+(-5)=-2
  = x^2-2*x-15=(x+3)*(x-5)
  Check: multiply the factors:  (x+3)*(x-5)=(x^2-2*x-15)
   FlowCE answer: (x+3)*(x-5)
== factor(6x^2-13x-28)   [ok, 5 steps]
  Split the middle term (ac method):  6*(-28)=-168,8+(-21)=-13
  = 6*x^2-13*x-28=(6*x^2+8*x-21*x-28)
  Factor by grouping:  6*x^2-13*x-28=2*x*(3*x+4)-7*(3*x+4)
  = 6*x^2-13*x-28=(2*x-7)*(3*x+4)
  Check: multiply the factors:  (2*x-7)*(3*x+4)=(6*x^2-13*x-28)
   FlowCE answer: (3*x+4)*(2*x-7)
== factor(2x^2+7x+3)   [ok, 5 steps]
  Split the middle term (ac method):  2*3=6,6+1=7
  = 2*x^2+7*x+3=(2*x^2+6*x+x+3)
  Factor by grouping:  2*x^2+7*x+3=2*x*(x+3)+1*(x+3)
  = 2*x^2+7*x+3=(2*x+1)*(x+3)
  Check: multiply the factors:  (2*x+1)*(x+3)=(2*x^2+7*x+3)
   FlowCE answer: (2*x+1)*(x+3)
== factor(12x^2-7x-10)   [ok, 5 steps]
  Split the middle term (ac method):  12*(-10)=-120,8+(-15)=-7
  = 12*x^2-7*x-10=(12*x^2+8*x-15*x-10)
  Factor by grouping:  12*x^2-7*x-10=4*x*(3*x+2)-5*(3*x+2)
  = 12*x^2-7*x-10=(4*x-5)*(3*x+2)
  Check: multiply the factors:  (4*x-5)*(3*x+2)=(12*x^2-7*x-10)
   FlowCE answer: (3*x+2)*(4*x-5)
== factor(x^4-18x^2-40)   [ok, 8 steps]
  Quadratic form: substitute u:  x^4-18*x^2-40=u^2-18*u-40,u=x^2
  Two numbers: product c, sum b:  2*(-20)=-40,2+(-20)=-18
  = x^4-18*x^2-40=(x^2+2)*(x^2-20)
  No whole numbers: roots by the formula:  x=(±sqrt(80))/2
  = x=-2*sqrt(5),x=2*sqrt(5)
  = x^2-20=(x+2*sqrt(5))*(x-2*sqrt(5))
  = x^4-18*x^2-40=((x^2+2)*(x+2*sqrt(5))*(x-2*sqrt(5)))
  Check: multiply the factors:  (x^2+2)*(x+2*sqrt(5))*(x-2*sqrt(5))=(x^4-18*x^2-40)
   FlowCE answer: (x^2+2)*(x+2*sqrt(5))*(x-2*sqrt(5))
== factor(x^4-5x^2+4)   [ok, 8 steps]
  Quadratic form: substitute u:  x^4-5*x^2+4=u^2-5*u+4,u=x^2
  Two numbers: product c, sum b:  (-1)*(-4)=4,(-1)+(-4)=-5
  = x^4-5*x^2+4=(x^2-1)*(x^2-4)
  Difference of squares:  x^2-1=x^2-1^2=(x-1)*(x+1)
  = x^4-5*x^2+4=((x-1)*(x+1)*(x^2-4))
  Difference of squares:  x^2-4=x^2-2^2=(x-2)*(x+2)
  = x^4-5*x^2+4=((x-1)*(x+1)*(x-2)*(x+2))
  Check: multiply the factors:  (x-1)*(x+1)*(x-2)*(x+2)=(x^4-5*x^2+4)
   FlowCE answer: (x-1)*(x+1)*(x-2)*(x+2)
== factor(x^6+7x^3-8)   [ok, 10 steps]
  Quadratic form: substitute u:  x^6+7*x^3-8=u^2+7*u-8,u=x^3
  Two numbers: product c, sum b:  (-1)*8=-8,(-1)+8=7
  = x^6+7*x^3-8=(x^3-1)*(x^3+8)
  Difference of cubes:  x^3-1=x^3-1^3=(x-1)*(x^2+x+1)
  = x^6+7*x^3-8=((x-1)*(x^2+x+1)*(x^3+8))
  SOAP: Same, Opposite, Always Positive:  -1,+x,+1
  Sum of cubes:  x^3+8=x^3+2^3=(x+2)*(x^2-2*x+4)
  = x^6+7*x^3-8=((x-1)*(x^2+x+1)*(x+2)*(x^2-2*x+4))
  SOAP: Same, Opposite, Always Positive:  +2,-2*x,+4
  Check: multiply the factors:  (x-1)*(x^2+x+1)*(x+2)*(x^2-2*x+4)=(x^6+7*x^3-8)
   FlowCE answer: (x-1)*(x+2)*(x^2+x+1)*(x^2-2*x+4)
== factor(64x^6-729y^3)   [ok, 3 steps]
  Difference of cubes:  64*x^6-729*y^3=(4*x^2)^3-(9*y)^3=(4*x^2-9*y)*(16*x^4+36*x^2*y+81*y^2)
  SOAP: Same, Opposite, Always Positive:  -9*y,+36*x^2*y,+81*y^2
  Check: multiply the factors:  (4*x^2-9*y)*(16*x^4+36*x^2*y+81*y^2)=(64*x^6-729*y^3)
   FlowCE answer: -(9*y-4*x^2)*(16*x^4+81*y^2+36*y*x^2)
== factor(x^6-64)   [ok, 8 steps]
  Difference of squares:  x^6-64=(x^3)^2-8^2=(x^3-8)*(x^3+8)
  Difference of cubes:  x^3-8=x^3-2^3=(x-2)*(x^2+2*x+4)
  = x^6-64=((x-2)*(x^2+2*x+4)*(x^3+8))
  SOAP: Same, Opposite, Always Positive:  -2,+2*x,+4
  Sum of cubes:  x^3+8=x^3+2^3=(x+2)*(x^2-2*x+4)
  = x^6-64=((x-2)*(x^2+2*x+4)*(x+2)*(x^2-2*x+4))
  SOAP: Same, Opposite, Always Positive:  +2,-2*x,+4
  Check: multiply the factors:  (x-2)*(x^2+2*x+4)*(x+2)*(x^2-2*x+4)=(x^6-64)
   FlowCE answer: (x-2)*(x+2)*(x^2-2*x+4)*(x^2+2*x+4)
== factor(x^6-y^6)   [ok, 8 steps]
  Difference of squares:  x^6-y^6=(x^3)^2-(y^3)^2=(x^3-y^3)*(x^3+y^3)
  Difference of cubes:  x^3-y^3=x^3-y^3=(x-y)*(x^2+y^2+x*y)
  = x^6-y^6=((x-y)*(x^2+y^2+x*y)*(x^3+y^3))
  SOAP: Same, Opposite, Always Positive:  -y,+x*y,+y^2
  Sum of cubes:  x^3+y^3=x^3+y^3=(x+y)*(x^2+y^2-x*y)
  = x^6-y^6=((x-y)*(x^2+y^2+x*y)*(x+y)*(x^2+y^2-x*y))
  SOAP: Same, Opposite, Always Positive:  +y,-x*y,+y^2
  Check: multiply the factors:  (x-y)*(x^2+y^2+x*y)*(x+y)*(x^2+y^2-x*y)=(x^6-y^6)
   FlowCE answer: (x-y)*(x+y)*(x^2+y^2+x*y)*(x^2+y^2-x*y)
== factor(64x^6-729y^6)   [ok, 8 steps]
  Difference of squares:  64*x^6-729*y^6=(8*x^3)^2-(27*y^3)^2=(8*x^3-27*y^3)*(8*x^3+27*y^3)
  Difference of cubes:  8*x^3-27*y^3=(2*x)^3-(3*y)^3=(2*x-3*y)*(4*x^2+9*y^2+6*x*y)
  = 64*x^6-729*y^6=((2*x-3*y)*(4*x^2+9*y^2+6*x*y)*(8*x^3+27*y^3))
  SOAP: Same, Opposite, Always Positive:  -3*y,+6*x*y,+9*y^2
  Sum of cubes:  8*x^3+27*y^3=(2*x)^3+(3*y)^3=(2*x+3*y)*(4*x^2+9*y^2-6*x*y)
  = 64*x^6-729*y^6=((2*x-3*y)*(4*x^2+9*y^2+6*x*y)*(2*x+3*y)*(4*x^2+9*y^2-6*x*y))
  SOAP: Same, Opposite, Always Positive:  +3*y,-6*x*y,+9*y^2
  Check: multiply the factors:  (2*x-3*y)*(4*x^2+9*y^2+6*x*y)*(2*x+3*y)*(4*x^2+9*y^2-6*x*y)=(64*x^6-729*y^6)
   FlowCE answer: (2*x+3*y)*(4*x^2+9*y^2-6*x*y)*(2*x-3*y)*(4*x^2+9*y^2+6*x*y)
== factor(x^12-1)   [ok, 13 steps]
  Difference of squares:  x^12-1=(x^6)^2-1^2=(x^6-1)*(x^6+1)
  Difference of squares:  x^6-1=(x^3)^2-1^2=(x^3-1)*(x^3+1)
  = x^12-1=((x^3-1)*(x^3+1)*(x^6+1))
  Difference of cubes:  x^3-1=x^3-1^3=(x-1)*(x^2+x+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x^3+1)*(x^6+1))
  SOAP: Same, Opposite, Always Positive:  -1,+x,+1
  Sum of cubes:  x^3+1=x^3+1^3=(x+1)*(x^2-x+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x+1)*(x^2-x+1)*(x^6+1))
  SOAP: Same, Opposite, Always Positive:  +1,-x,+1
  Sum of cubes:  x^6+1=(x^2)^3+1^3=(x^2+1)*(x^4-x^2+1)
  = x^12-1=((x-1)*(x^2+x+1)*(x+1)*(x^2-x+1)*(x^2+1)*(x^4-x^2+1))
  SOAP: Same, Opposite, Always Positive:  +1,-x^2,+1
  Check: multiply the factors:  (x-1)*(x^2+x+1)*(x+1)*(x^2-x+1)*(x^2+1)*(x^4-x^2+1)=(x^12-1)
   FlowCE answer: (x-1)*(x+1)*(x^2+1)*(x^2+x+1)*(x^2-x+1)*(x^4-x^2+1)
```

### What changed

- `src/steps.cc`
  - enum `R_FQFORM, R_FSOAP, R_FCHECK` after `R_FREORD` and the three rows in `RULES[]` (template `T_A`);
    `static_assert(sizeof(RULES)/sizeof(RULES[0])==R_NRULES)` after the table.
  - `static bool alg2_`, set by `factor_steps` around `fac_steps`: the new lines appear only for `factor(...)`
    itself, never for `eq_factor`, `fac_part` (solve, factor-and-cancel, partial fractions, inequalities).
  - `sg()` (signed term text) moved from the F4 section to before `two_terms` (same body, it is also used there).
  - `two_terms`: the SOAP step after a cubes step (Same = the second term of the first factor, Opposite and Always
    Positive = the middle and last terms of the trinomial as it is printed).
  - `ffac1`: when a whole line follows a cubes step, the SOAP step goes after the whole line (otherwise the whole line
    would be drawn inside the SOAP step).
  - new `qform()` and its two calls in `trinomial` (a = 1 branch, ac branch): for a trinomial in x^k, k > 1; not shown
    when the problem has a name `u` or `u` is assigned, nor for a perfect square.
  - `factor_steps`: the check step `prodq(F_) = P0_` after a successful chain, not when the first step is a
    "does not factor" step.
- `tools/hostgiac/factorcheck.py`: new shapes `qform`, `soap`, `check`; every result with steps must end with exactly one
  check step (method 9); `verified:` line counts them.
  Checks: qform: Q with u put back as x^k equals P (evaluated), P divides the input; soap: right after a cubes step
  (skipping a whole line), signs same/opposite/+ for sum/difference, terms are terms of the factors (text);
  check: last step, left side equals the chain's last product and the input (evaluated), same factor count as the
  answer, right side is the input.
- `tests/host/factor/selftest/`: 7 existing right outputs got the check line (their chains are unchanged); new
  `ok_soap_cubes`, `ok_soap_whole`, `ok_quadratic_form`, and wrong ones `bad_soap_signs`, `bad_soap_terms`,
  `bad_quadratic_form`, `bad_check_wrong`, `bad_check_missing`, `bad_check_not_last`. 36 outputs (11 right, 25 wrong), 0 mistakes.
- `tests/host/factor/corpus_alg2.txt` (122 problems, 15 per method; method 8 has 15 incl. the user's example) and
  `golden/alg2.in`/`alg2.txt`.
- `tools/hostgiac/golden_diff_proof.py`, goldens regenerated.

### Golden-diff proof

`python tools/hostgiac/golden_diff_proof.py 487df2d` (the commit before any source change): the new goldens with the
Check, SOAP and Quadratic form lines removed and the header's step count reduced by their number equal the old ones:

```
callers: byte-identical
317 problems, 0 unexplained differences
lines removed: Check 271, SOAP 28, Quadratic form 9
```

(317 = all goldens except callers and todo_multivar; the other 46 are "does not factor" problems, which get no check step.)
`tests/host/opt` goldens: `steps_calc`, `steps_misc`, `steps_apps`, `analysis`, `answers_*`, `forms` identical; `render.txt`
changed in 3 of its 4 `factor(...)` entries (`6x^2+7x-3`, `x*y+6+2x+3y`, `2x^3*y-8x*y^3`: one more stop, new image hashes);
`factor(x^2+9)` (does not factor) is unchanged.

### Test results

```
factor tests: 33 passed, 0 failed, 0 known-wrong          (goldens, every corpus incl. corpus_alg2 and tools/hostgiac/corpus_factor_*, selftest, todo_multivar)
selftest: 36 outputs (11 right, 25 wrong), 0 mistakes
opt goldens: 11 passed, 0 failed
summary: 227 cases, 0 failed; fuzz 200000 steps, 0 failures        (run_mathedit_tests.sh)
SUMMARY: 266 cases, 266 passed, 0 failed ...                       (run_tiinput_tests.sh)
495 cases, 495 passed, 0 failed                                    (factor_able/run_able_tests.sh)
```

corpus_alg2: `122 problems: 122 pass, 0 fail ... 14 quadratic-form lines, 49 SOAP lines, 122 check steps`.

### Size

`optimize`: `_DEMO.bin` 2,789,207 B, room left 28,838 B.  `alg2-steps`: 2,790,775 B, room left 27,270 B (+1,568 B, `[build] OK`).

### Render (`-V`, one problem per method, every stop looked at)

`6x^2y+9xy^2`, `100x^4-121y^6`, `8x^3+27`, `10x^3+5x^2+2xy+y`, `x^2-5x+6`, `6x^2-13x-28`, `x^4-18x^2-40`, `x^6-64`:
titles present, nothing clipped, the check step is the last step before the ANSWER box in every one. SOAP:
words in a math line draw italic with underscores (a text identifier with spaces), so the words are in the rule title and
the math line is the three signed terms; the display drops the commas and spaces them (`+3   -6x   +9`), which reads in the title's order.
Quadratic form line shows `x^4-18x^2-40 = u^2-18u-40    u = x^2` on one line. The `10x^3+...+y` check line is the widest and
fits with the right edge close to the screen edge.

### Not done / chosen not to

- No intermediate product line in the check step for three or more factors: one line, product = polynomial.
- Quadratic form: one line only; the factoring in u (`(u+2)(u-20)`) is not shown separately, the next steps work on x^k as before.
- `factor(x^6+27)` still has no steps (giac splits `x^4-3x^2+9` over the integers, the engine does not); existing limit, not changed.
- 6x^4-13x^2-28 goes on to the quadratic formula (giac's answer has sqrt(14)); existing behaviour.
- Size is 68 B above the brief's 1.5 KB guess.

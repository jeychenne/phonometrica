Mathematics
===========

The operators are described in :doc:`/scripting/tutorial/language`. The functions marked with an asterisk also accept an :doc:`array <array>`, in which case they apply to each value.

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Function
     - Result
   * - ``abs(x)``\ \*
     - Absolute value
   * - ``sqrt(x)``\ \*
     - Square root
   * - ``exp(x)``\ \*
     - Exponential
   * - ``log(x)``\ \*
     - Natural logarithm
   * - ``log2(x)``\ \*, ``log10(x)``\ \*
     - Logarithm in base 2 and in base 10
   * - ``sin(x)``\ \*, ``cos(x)``\ \*, ``tan(x)``\ \*
     - Trigonometric functions (angle in radians)
   * - ``asin(x)``\ \*, ``acos(x)``\ \*, ``atan(x)``\ \*
     - Inverse trigonometric functions
   * - ``atan2(y, x)``
     - Angle of the point (*x*, *y*)
   * - ``min(x, y)``, ``max(x, y)``
     - Smaller and larger of two numbers

.. function:: round(x as Number [, ndigits as Integer])

Rounds a number to the nearest integer, or to ``ndigits`` decimals: ``round(3.14159, 2)`` is 3.14. A number that is exactly halfway between two values is rounded away from zero: ``round(2.5)`` is 3, and ``round(-2.5)`` is -3. It also accepts an array.

------------

.. function:: floor(x)
              ceil(x)

Round a number down or up: ``floor(3.7)`` is 3, and ``ceil(3.2)`` is 4. They also accept an array.

------------

.. function:: random()

Returns a random number between 0 (included) and 1 (excluded).


Constants
---------

``PI`` is the number π (3.14159...), and ``E`` the base of the natural logarithm (2.71828...). These names, and those of the special values below, always designate the same number: a script cannot use them for its own variables, parameters, functions or classes.


Special values
--------------

The division of a number by zero yields ``inf`` (infinity), or ``nan`` if both are zero, whereas an integer division (``div``) by zero is an error. ``nan`` represents an undefined result or a missing value in a column. Both names can be used in a script, like ``PI`` and ``E``, and their type is ``Float``. Negative infinity is written ``-inf``.

.. code:: phon

    var f1 = @[300, nan, 500]
    print(f1)                                # [300, nan, 500]

    var smallest = inf
    for x in [12, 7, 9] do
        if x < smallest then
            smallest = x
        end
    end
    print(smallest)                          # 7

.. function:: is_nan(x as Number)

Returns ``true`` if ``x`` is ``nan``. Note that ``x == nan`` is always false, since ``nan`` is different from all values, including itself. The comparisons ``<``, ``<=``, ``>`` and ``>=`` with ``nan`` are also false.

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

.. _random-numbers:

Random numbers
--------------

.. function:: random([n as Integer])
              random([n as Integer,] distribution as String [, options as Table])

Returns a random number between 0 (included) and 1 (excluded) or, with the name of a ``distribution``, a number drawn from this distribution. If ``n`` is given, the result is an array of ``n`` independent numbers.

The names of the distributions and of their parameters are the same as those of the :ref:`model families <stat-model-families>`, when there is an equivalent:

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Distribution
     - Parameters
   * - ``"uniform"``
     - ``min`` (0 by default) and ``max`` (1 by default)
   * - ``"gaussian"``
     - ``mean`` (0 by default) and ``sd``, the standard deviation (1 by default)
   * - ``"student"``
     - ``mean`` (0 by default), ``sigma``, the scale (1 by default), and ``nu``, the degrees of freedom
   * - ``"binomial"``
     - ``p``, the probability of obtaining 1 rather than 0
   * - ``"poisson"``
     - ``mean``
   * - ``"negbin"``
     - ``mean`` and ``theta``. The variance is ``mean + mean ^ 2 / theta``
   * - ``"beta"``
     - ``mean``, between 0 and 1, and ``phi``, the precision
   * - ``"gamma"``
     - ``shape`` and ``rate`` (1 by default)

A parameter without a default value must be given. It can be an array, which contains one value per number to draw. This makes it possible to simulate data, for example in order to estimate the power of an experiment. The following script simulates the F1 of 20 speakers for two vowels whose means differ by 40 Hz:

.. code:: phon

    set_seed(42)
    var speaker = random(20, "gaussian", mean = 500, sd = 30)      # mean of each speaker
    var closed = random("gaussian", mean = speaker, sd = 50)
    var open = random("gaussian", mean = speaker + 40, sd = 50)
    print(round(mean(open - closed), 1))

------------

.. function:: set_seed(seed as Integer)

Chooses the starting point of the random numbers, so that a script always yields the same results. After ``set_seed(42)``, for instance, the sequence of numbers is the same each time the script is run, on all systems (the last decimals can differ). It applies to all the functions that use random numbers, i.e. :func:`random`, :func:`shuffle`, :func:`sample` and :func:`get_draws`, until the end of the session.

If a script does not call this function, its random numbers are different each time. The results of :func:`parallel_map` can also be reproduced, regardless of the number of cores. The function :func:`dharma` has its own option ``seed``.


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

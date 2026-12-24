## EEMBC

| Тест | Без профилировщика, среднее, мс | С профилировщиком, среднее, мс | Изменение времени, % |
|---|---:|---:|---:|
| Chess | 3378,8 | 2798,0 | −17,19 |
| Cryptography | 2419,0 | 2121,8 | −12,29 |
| kXML | 657,0 | 664,8 | +1,19 |
| Parallel | 502,0 | 481,8 | −4,02 |
| PNG Decoding | 2144,6 | 1678,6 | −21,73 |
| Regular Expressions | 599,6 | 612,4 | +2,13 |
| `GRAND TOTAL` (сумма всех замеров), мс | 48505 | 41787 | −13,85 |

## Cangjie Benchmarks

| Тест | Запусков на режим | Без профилировщика, среднее, мс | С профилировщиком, среднее, мс | Изменение времени, % |
|---|---:|---:|---:|---:|
| `complex/json` | 5 | 3845,6 | 3684,2 | −4,20 |
| `complex/tracer-records` | 5 | 3840,8 | 3958,6 | +3,07 |
| `complex/cd` | 5 | 3889,2 | 3840,4 | −1,25 |
| `complex/tracer` | 5 | 3776,2 | 3580,2 | −5,19 |
| `renaissance/kmeans` (record) | 5 | 4570,2 | 3791,2 | −17,05 |
| `renaissance/kmeans` (class) | 5 | 4102,8 | 3745,4 | −8,71 |
| `matrix` (record) | 5 | 3958,4 | 3689,8 | −6,79 |
| `matrix` (class) | 5 | 3903,2 | 3764,2 | −3,56 |
| `small/array2` | 5 | 4000,6 | 3596,0 | −10,11 |
| `small/tuple` | 5 | 2915,6 | 2894,2 | −0,73 |
| `small/hashmap` | 5 | 3739,0 | 3735,2 | −0,10 |
| `small/array1` | 5 | 3854,8 | 3553,6 | −7,81 |

## Сравнение с ручным инлайном

Изменение времени указано относительно `regular`.

### Recursive tree

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 8199,8 | 106711 | 0,00 |
| `manual inlined` | 6803,1 | 106847 | −17,03 |
| `with-inliner-with-promotion` | 7332,4 | 106711 | −10,58 |
| `with-inliner-no-promotion` | 7361,2 | 106711 | −10,49 |

### Arrays

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4582,8 | 110727 | 0,00 |
| `manual abs-inlined` | 4406,2 | 110691 | −3,85 |
| `manual abs-compute-inlined` | 4436,7 | 110515 | −3,19 |
| `with-inliner-with-promotion` | 4392,7 | 110727 | −4,15 |
| `with-inliner-no-promotion` | 4396,7 | 110727 | −4,22 |

### Large method: complex fast path

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 9446,7 | 109595 | 0,00 |
| `manual inlined without specialization` | 9662,1 | 109579 | +2,28 |
| `manual inlined with specialization` | 9684,9 | 108811 | +2,52 |
| `with-inliner-with-promotion` | 9419,0 | 109595 | −0,29 |
| `with-inliner-no-promotion` | 9444,6 | 109595 | −0,19 |

### Large method: simple fast path

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4793,1 | 109123 | 0,00 |
| `manual inlined without specialization` | 4871,1 | 109079 | +1,63 |
| `manual inlined with specialization` | 4794,7 | 108627 | +0,03 |
| `with-inliner-with-promotion` | 4779,4 | 109123 | −0,29 |
| `with-inliner-no-promotion` | 4791,6 | 109123 | +0,04 |

### Nonvolatile registers

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4373,6 | 105735 | 0,00 |
| `manual inlined` | 3836,8 | 105623 | −12,27 |
| `with-inliner-with-promotion` | 3905,0 | 105735 | −10,71 |
| `with-inliner-no-promotion` | 4236,7 | 105735 | −3,41 |

### Max nonvolatile registers

| Вариант | Время, мс | Размер CBC, байт | Изменение времени, % |
| --- | ---: | ---: | ---: |
| `regular` | 4998,6 | 106195 | 0,00 |
| `manual inlined` | 4817,9 | 106091 | −3,62 |
| `with-inliner-with-promotion` | 4744,0 | 106195 | −5,09 |
| `with-inliner-no-promotion` | 5120,2 | 106195 | +1,45 |

## acevec
| `n` | Пар запусков | Без профилировщика, с | С профилировщиком, с | Изменение времени, % |
|---:|---:|---:|---:|---:|
| 5000 | 3 | 57,10 | 52,96 | −7,3 |

/**
 * Численная демонстрация material_network.inc на непрозрачном фрагменте.
 * Читает матрицы из каталога RSE. Возвращает отклик до обработки материала.
 */
function dense(input, weights, bias) {
  return weights.map((row,i) => row.reduce((sum,w,j) => sum + w*input[j], bias?.[i] ?? 0));
}

/** Подготавливает функцию вывода из весов RSE. При неверных размерах выбрасывает ошибку. */
export function compileNetwork(data) {
  const hidden = data['0.weight'].length;
  const dimensions = [25,hidden,hidden*2/3,4];
  if (![48,96].includes(hidden)) throw new Error('Unexpected network size');
  for (const [i,layer] of [0,2,4].entries()) {
    const matrix = data[layer+'.weight'], bias = data[layer+'.bias'];
    if (matrix.length !== dimensions[i+1] || bias.length !== matrix.length ||
        !bias.every(Number.isFinite) || matrix.some(row => row.length !== dimensions[i] ||
        !row.every(Number.isFinite))) throw new Error('Invalid weights');
  }
  function run(values) {
    for (const layer of [0,2]) {
      values = dense(values,data[layer+'.weight'],data[layer+'.bias']).map(v => Math.max(0,v));
    }
    return dense(values,data['4.weight']);
  }
  // Как в pack(): вычитаем отклик на ровную поверхность вместо обученного смещения.
  const baseline = run(Array(25).fill(0));
  return pixels => {
    const luma = Array.from({length:25},(_,i) =>
      (.299*pixels[4*i]+.587*pixels[4*i+1]+.114*pixels[4*i+2])/255);
    const patch = luma.map(v => v-luma[12]);
    const peak = Math.max(...patch.map(Math.abs));
    if (peak < .001) return [0,0,0,0];
    const raw = run(patch).map((v,i) => v-baseline[i]);
    const average = raw.reduce((a,b) => a+b,0)/4;
    const phases = raw.map(v => v-average);
    const limit = Math.min(1,.55*peak/Math.max(.000001,...phases.map(Math.abs)));
    return phases.map(v => v*limit*255);
  };
}

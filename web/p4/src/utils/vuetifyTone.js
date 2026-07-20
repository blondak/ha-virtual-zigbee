export function toneColor(tone) {
  if (tone === 'success') {
    return 'success'
  }
  if (tone === 'warning') {
    return 'warning'
  }
  if (tone === 'danger' || tone === 'error') {
    return 'error'
  }
  return 'secondary'
}

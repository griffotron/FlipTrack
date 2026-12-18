// The date formats time mode can show. The index is what the board stores (`datefmt <n>`), so the order must match the
// firmware's buildDate(). The examples are built from today's date so the list reads naturally.

const DAYS = ['SUN', 'MON', 'TUE', 'WED', 'THU', 'FRI', 'SAT']
const MONTHS = ['JAN', 'FEB', 'MAR', 'APR', 'MAY', 'JUN', 'JUL', 'AUG', 'SEP', 'OCT', 'NOV', 'DEC']

const two = (n: number) => String(n).padStart(2, '0')

export const DATE_FORMATS: { description: string; example: (d: Date) => string }[] = [
  { description: 'day, month', example: (d) => `${two(d.getDate())} ${MONTHS[d.getMonth()]}` },
  { description: 'weekday, day', example: (d) => `${DAYS[d.getDay()]} ${two(d.getDate())}` },
  { description: 'weekday, day, month', example: (d) => `${DAYS[d.getDay()]} ${two(d.getDate())} ${MONTHS[d.getMonth()]}` },
  { description: 'month, day', example: (d) => `${MONTHS[d.getMonth()]} ${two(d.getDate())}` },
  { description: 'day/month', example: (d) => `${two(d.getDate())}/${two(d.getMonth() + 1)}` },
  { description: 'day/month/year', example: (d) => `${two(d.getDate())}/${two(d.getMonth() + 1)}/${two(d.getFullYear() % 100)}` },
  { description: 'month/day (US)', example: (d) => `${two(d.getMonth() + 1)}/${two(d.getDate())}` },
  { description: 'month/day/year (US)', example: (d) => `${two(d.getMonth() + 1)}/${two(d.getDate())}/${two(d.getFullYear() % 100)}` },
]
